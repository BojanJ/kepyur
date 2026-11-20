#include "frontend.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

#include "fft.h"
#include "hdz.h"
#include "tables.h"

namespace hdz {

namespace {

using cf = std::complex<float>;
constexpr double FS = 27e6, SP = FS / N;  // sample rate, carrier spacing
constexpr int ACQ_SYMS = 200;             // symbols cp_start averages (ofdm.symbols)
constexpr int SEARCH_SYMS = 64;           // symbols whose power lines the band up with the mask
constexpr double KP = 0.1, KI = 0.0025, KF = 0.02;  // timing (proportional, integral) and carrier loop gains

int carrier(int j) { return j - 513; }  // ofdm.K
int bin(int k) { return k + 513; }

// Carrier sets of ofdm.py, as bin lists / masks in ofdm.K order.
struct Layout {
  int pil[24];
  int comb[112];   // ofdm.COMB: K = 4 mod 8, |K| <= 444, ascending
  uint8_t data[N], scale[N], all_data[N], band[N];
  int occupied[N], n_occupied = 0, hole[16], n_hole = 0, n_scale = 0, n_data = 0, n_all_data = 0;
  uint8_t g[16];   // 16QAM point -> the four stream bits before the XOR (thumb.stream_bits)
  Layout() {
    for (int i = 0; i < 24; i++) pil[i] = bin(PILOTS[i]);
    int n = 0;
    for (int j = 0; j < N; j++) {
      const int k = carrier(j);
      const bool is_pil = std::find(PILOTS.begin(), PILOTS.end(), k) != PILOTS.end();
      band[j] = std::abs(k) <= 444;
      if (band[j] && ((k % 8) + 8) % 8 == 4) comb[n++] = j;
      data[j] = band[j] && std::abs(k) >= 12 && !is_pil;          // ofdm.DATA
      scale[j] = data[j] && ((k % 8) + 8) % 8 != 4;                // equalize's scale set
      all_data[j] = DATA_CELL[0][j] & DATA_CELL[1][j] & DATA_CELL[2][j] & DATA_CELL[3][j];
      if (band[j] && !(k >= -8 && k <= 3)) occupied[n_occupied++] = k;
      n_scale += scale[j], n_data += data[j], n_all_data += all_data[j];
      if (k >= -8 && k <= 3 && k != 0) hole[n_hole++] = k;
    }
    for (int q = 0; q < 16; q++) {
      const int fi = q >> 2, fq = q & 3;
      g[q] = uint8_t((fi >= 2) | (fq >= 2) << 1 | (fi == 0 || fi == 3) << 2 | (fq == 0 || fq == 3) << 3);
    }
  }
};
const Layout LAY;

double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

double wrap(double a) { return a - 2 * M_PI * std::floor((a + M_PI) / (2 * M_PI)); }

// dst[i] = src[i] * exp(i (a + b i)) for i < n (in place allowed): 8 independent rotators stepping 8 at a time,
// re-seeded every 256 (no drift; vectorises where one chained rotator cannot)
void spin(const cf *src, cf *dst, int n, double a, double b) {
  cf base[8];
  for (int l = 0; l < 8; l++) base[l] = std::polar(1.0f, float(b * l));
  const cf st = std::polar(1.0f, float(8 * b));
  for (int i0 = 0; i0 < n; i0 += 256) {
    const cf r0 = std::polar(1.0f, float(std::remainder(a + b * i0, 2 * M_PI)));
    cf r[8];
    for (int l = 0; l < 8; l++) r[l] = r0 * base[l];
    const int m = std::min(256, n - i0);
    int i = 0;
    for (; i + 8 <= m; i += 8) {
      for (int l = 0; l < 8; l++) dst[i0 + i + l] = src[i0 + i + l] * r[l];
      for (int l = 0; l < 8; l++) r[l] *= st;
    }
    for (int l = 0; i < m; i++, l++) dst[i0 + i] = src[i0 + i] * r[l];
  }
}

}  // namespace

FrontEnd::FrontEnd(double offset_hz, int avg_cycles)
    : offset_hz_(offset_hz),
      avg_(4 * std::max(1, avg_cycles)),
      rs_(offset_hz),
      rs_out_(4096 * 27 / 40 + 2),
      ring_(RING),
      pref_(24),
      win_(size_t(avg_) * N),
      win_ph_(avg_),
      h2_sum_(112),
      h2_cnt_(112),
      fft_buf_(N),
      eq_(N),
      pow_bins_(N),
      amp_(112),
      rot_(112),
      cells_(STREAM) {}

void FrontEnd::push(const int16_t *iq, size_t pairs, const FrameFn &on_frame) {
  while (pairs) {
    const size_t n = std::min<size_t>(pairs, 4096);
    const double t0 = now();
    const size_t got = rs_.process(iq, n, rs_out_.data());
    prof_.resample += now() - t0;
    iq += 2 * n, pairs -= n;
    push_resampled(rs_out_.data(), got, on_frame);
  }
}

void FrontEnd::push_resampled(const cf *y, size_t n, const FrameFn &on_frame) {
  while (n) {  // in pieces push's size, so the ring never laps what run() still needs
    const size_t m = std::min<size_t>(n, 4096 * Resampler::UP / Resampler::DOWN + 2);
    for (size_t i = 0; i < m; i++) ring_[(ny_ + i) & (RING - 1)] = y[i];
    ny_ += m, y += m, n -= m;
    run(on_frame);
  }
}

void FrontEnd::run(const FrameFn &on_frame) {
  for (;;) {
    if (!locked_ && !acquire()) return;
    if (locked_) {
      track(on_frame);
      if (locked_) return;  // waiting for samples
    }
  }
}

// ofdm.cp_start over 200 symbols, then ofdm.symbols' whole-carrier search. True when locked.
bool FrontEnd::acquire() {
  const uint64_t need = uint64_t(ACQ_SYMS) * T + N + CP;
  if (ny_ > RING / 2 && acq_from_ < ny_ - RING / 2) acq_from_ = ny_ - RING / 2;  // stale: start from recent samples
  if (ny_ < acq_from_ + need) return false;
  const uint64_t a = acq_from_;
  std::complex<double> f[T] = {};
  double power = 0;
  for (int s = 0; s < ACQ_SYMS; s++)
    for (int n = 0; n < T; n++) {
      const uint64_t p = a + uint64_t(s) * T + n;
      f[n] += std::complex<double>(at(p) * std::conj(at(p + N)));
    }
  for (uint64_t p = a; p < a + need; p++) power += std::norm(at(p));
  power /= double(need);
  std::complex<double> w = 0, best_w = 0;
  int best_i = 0;
  for (int m = 0; m < CP; m++) w += f[m];
  for (int i = 0; i < T; i++) {
    if (std::abs(w) > std::abs(best_w)) best_w = w, best_i = i;
    w += f[(i + CP) % T] - f[i];
  }
  const double metric = std::abs(best_w) / (CP * ACQ_SYMS * power + 1e-30);
  if (metric < 0.5) {  // no cyclic prefix: not an HDZero signal (at this offset)
    acq_from_ += uint64_t(ACQ_SYMS / 2) * T;
    return false;
  }
  const double fine = -std::arg(best_w) / (2 * M_PI) * FS / N;
  // power per FFT bin over SEARCH_SYMS symbols, then the whole-carrier shift that lines the occupied band and the
  // empty centre carriers up with the mask
  std::vector<double> &p = pow_bins_;
  std::fill(p.begin(), p.end(), 0.0);
  for (int s = 0; s < SEARCH_SYMS; s++) {
    const uint64_t st = a + best_i + uint64_t(s) * T + CP - BACK;
    for (int n = 0; n < N; n++) fft_buf_[n] = at(st + n) * std::polar(1.0f, float(-2 * M_PI * std::fmod(fine * double(st + n - a) / FS, 1.0)));
    fft1024(fft_buf_.data());
    for (int n = 0; n < N; n++) p[n] += std::norm(fft_buf_[n]);
  }
  int best_d = 0;
  double best_score = -1e300, occ = 0, hole = 0;
  for (int d = -6; d <= 6; d++) {
    double o = 0, h = 0;
    for (int i = 0; i < LAY.n_occupied; i++) o += p[(LAY.occupied[i] + 1 + d) & (N - 1)];
    for (int i = 0; i < LAY.n_hole; i++) h += p[(LAY.hole[i] + 1 + d) & (N - 1)];
    o /= LAY.n_occupied, h /= LAY.n_hole;
    if (o - h > best_score) best_score = o - h, best_d = d, occ = o, hole = h;
  }
  if (!(hole < 0.25 * occ)) {  // no empty centre where the mask puts it: wrong offset, or not HDZero
    acq_from_ += uint64_t(ACQ_SYMS / 2) * T;
    return false;
  }
  locked_ = true;
  cfo_ = fine + best_d * SP;
  sym_t_ = double(a + best_i);
  drift_ = 0;
  nco_at_ = double(a), nco_phase_ = 0;
  have_ref_ = false;
  std::fill(ph_votes_, ph_votes_ + 4, 0.0f);
  bad_ = 0;
  sym_in_ = sym_out_ = last_frame_sym_ = 0;
  std::fill(h2_sum_.begin(), h2_sum_.end(), 0.0);
  std::fill(h2_cnt_.begin(), h2_cnt_.end(), 0);
  special_run_ = 0;
  in_frame_ = false;
  return true;
}

void FrontEnd::unlock() {
  if (in_frame_) dropped_++;
  in_frame_ = false;
  locked_ = false;
  acq_from_ = uint64_t(std::max(0.0, sym_t_));
}

void FrontEnd::fft_symbol(double start, cf *z) {
  const double w = start + CP - BACK;
  const uint64_t i = uint64_t(std::floor(w));
  const double frac = w - double(i);
  nco_phase_ = wrap(nco_phase_ + 2 * M_PI * cfo_ * (double(i) - nco_at_) / FS);
  nco_at_ = double(i);
  const uint64_t at0 = i & (RING - 1), first = std::min<uint64_t>(N, RING - at0);  // the ring may wrap
  std::copy(&ring_[at0], &ring_[at0] + first, fft_buf_.data());
  std::copy(ring_.data(), ring_.data() + (N - first), fft_buf_.data() + first);
  spin(fft_buf_.data(), fft_buf_.data(), N, -nco_phase_, -2 * M_PI * cfo_ / FS);
  fft1024(fft_buf_.data());
  // window `frac - BACK` samples off the prefix's end: undo its phase ramp; then fftshift (bin j = carrier j - 513,
  // natural frequency j - 512)
  const double ph = 2 * M_PI * (frac - BACK) / N;
  spin(fft_buf_.data() + N / 2, z, N / 2, -ph * N / 2, ph);
  spin(fft_buf_.data(), z + N / 2, N / 2, 0, ph);
}

void FrontEnd::track(const FrameFn &on_frame) {
  while (locked_) {
    const double w = sym_t_ + CP - BACK;
    if (double(ny_) < w + N + 1) return;
    const double t0 = now();
    cf *e = &win_[size_t(sym_in_ % avg_) * N];
    if (sym_in_ >= uint64_t(avg_)) {  // the symbol leaving the window takes its pilots with it
      const int ph = win_ph_[sym_in_ % avg_];
      for (int n = ph; n < 112; n += 4) h2_sum_[n] -= std::complex<double>(e[LAY.comb[n]] * e[LAY.comb[n]]), h2_cnt_[n]--;
    }
    fft_symbol(sym_t_, e);

    // common phase and timing slope from the continual pilots, against their running reference
    if (!have_ref_) {
      for (int i = 0; i < 24; i++) pref_[i] = e[LAY.pil[i]];
      have_ref_ = true;
    }
    std::complex<double> pz[24];
    for (int i = 0; i < 24; i++) pz[i] = std::complex<double>(e[LAY.pil[i]] * std::conj(pref_[i])) / (std::norm(pref_[i]) + 1e-30);
    double num = 0;
    for (int i = 0; i < 23; i++) num += std::arg(pz[i + 1] * std::conj(pz[i]));
    const double g0 = num / (PILOTS[23] - PILOTS[0]);
    std::complex<double> sum = 0;
    double mag = 0;
    for (int i = 0; i < 24; i++) pz[i] *= std::polar(1.0, -g0 * PILOTS[i]), sum += pz[i], mag += std::abs(pz[i]);
    const double c0 = std::arg(sum), coherence = std::abs(sum) / (mag + 1e-30);
    double sk = 0, sa = 0, skk = 0, ska = 0;
    for (int i = 0; i < 24; i++) {
      const double k = PILOTS[i], an = std::arg(pz[i] * std::polar(1.0, -c0));
      sk += k, sa += an, skk += k * k, ska += k * an;
    }
    const double g1 = (24 * ska - sk * sa) / (24 * skk - sk * sk), c1 = (sa - g1 * sk) / 24;
    const double c = c0 + c1, g = g0 + g1;
    bad_ = coherence < 0.5 ? bad_ + 1 : 0;
    if (bad_ >= 8) {
      unlock();
      return;
    }
    spin(e, e, N, -(c + g * carrier(0)), -g);  // e * exp(-i (c + g K)); then only the band
    std::fill(e, e + bin(-444), cf(0));
    std::fill(e + bin(444) + 1, e + N, cf(0));
    for (int i = 0; i < 24; i++) pref_[i] += (e[LAY.pil[i]] - pref_[i]) * (1.0f / 64);

    // the transmitter's centre sits one carrier above ours (ofdm.K), so the pilots turn by 2 pi x (window advance)
    // / N per symbol even with the carrier exact: only what is left over is a carrier error
    if (sym_in_ > 0) cfo_ += KF * wrap(c - last_c_ - 2 * M_PI * (w - last_w_) / N) / (2 * M_PI) * FS / T;
    last_c_ = c, last_w_ = w;

    // window timing loop: slope g = 2 pi delta / N, the window is delta samples late
    const double delta = g * N / (2 * M_PI);
    drift_ -= KI * delta;  // late = the symbols come sooner than we predict
    sym_t_ += T + drift_ - KP * delta;
    // ofdm.pilot_phase (the quarter of the comb whose median power is largest), as a vote only: the scattered
    // pilots step one quarter down the comb every symbol, so the phase follows that cycle and the votes pick its
    // offset (a single symbol's median can be wrong where ofdm.py's is taken as it comes)
    int meas = 0;
    float best = -1;
    for (int b = 0; b < 4; b++) {
      float pw[28];
      for (int n = 0; n < 28; n++) pw[n] = std::norm(e[LAY.comb[b + 4 * n]]);
      std::sort(pw, pw + 28);
      const float med = (pw[13] + pw[14]) / 2;
      if (med > best) best = med, meas = b;
    }
    const int off = int((meas + sym_in_) % 4);  // phase = (offset - symbol) mod 4
    for (int o = 0; o < 4; o++) ph_votes_[o] = ph_votes_[o] * 0.98f + (o == off);
    const int best_off = int(std::max_element(ph_votes_, ph_votes_ + 4) - ph_votes_);
    const int ph = int(((best_off - int(sym_in_ % 4)) % 4 + 4) % 4);
    win_ph_[sym_in_ % avg_] = uint8_t(ph);
    for (int n = ph; n < 112; n += 4) h2_sum_[n] += std::complex<double>(e[LAY.comb[n]] * e[LAY.comb[n]]), h2_cnt_[n]++;
    sym_in_++;
    prof_.sync_fft += now() - t0;
    // the window holds symbols sym_in_ - avg_ .. sym_in_ - 1: equalize the one at its centre
    if (sym_in_ >= uint64_t(avg_ / 2)) equalize_out(on_frame);
    // locked but no picture for 0.5 s: a lock taken across gaps in the samples can settle with the window off the
    // symbols while the continual pilots (the same every symbol) still look coherent; start over
    if (sym_out_ > last_frame_sym_ + NO_FRAME) {
      unlock();
      return;
    }
  }
}

void FrontEnd::equalize_out(const FrameFn &on_frame) {
  const double t0 = now();
  const bool done = equalize_symbol();
  prof_.equalize += now() - t0;
  if (done) on_frame(cells_.data(), n_cells_);
}

bool FrontEnd::equalize_symbol() {
  const uint64_t s = sym_out_++;
  const cf *e1 = &win_[size_t(s % avg_) * N];
  const int ph = win_ph_[s % avg_];
  // channel per comb carrier from the scattered pilots (z^2: their sign is unknown), interpolated over carriers
  double prev = 0;
  for (int n = 0; n < 112; n++) {
    const std::complex<double> h2 = h2_cnt_[n] ? h2_sum_[n] / double(h2_cnt_[n]) : std::complex<double>(1);
    amp_[n] = float(std::sqrt(std::abs(h2)));
    double a = std::arg(h2);
    if (n) a = prev + wrap(a - prev);  // np.unwrap
    prev = a;
    rot_[n] = float(a / 2);
  }
  // linear in between comb carriers (np.interp), amplitude and angle: one rotator per gap of 8 carriers
  for (int n = 0; n < 112; n++) {
    const int j0 = bin(-444 + 8 * n), len = n < 111 ? 8 : 1;
    const float da = n < 111 ? (amp_[n + 1] - amp_[n]) / 8 : 0, dr = n < 111 ? (rot_[n + 1] - rot_[n]) / 8 : 0;
    cf r = std::polar(1.0f, -rot_[n]);
    const cf step = std::polar(1.0f, -dr);
    for (int i = 0; i < len; i++, r *= step) eq_[j0 + i] = e1[j0 + i] * r * (1.0f / (amp_[n] + da * float(i) + 1e-30f));
  }
  // the 180 degrees, by the continual pilots' signs, below and above the centre
  for (int half = 0; half < 2; half++) {
    int vote = 0;
    for (int i = half * 12; i < half * 12 + 12; i++) vote += PILOT_SIGNS[i] * (eq_[LAY.pil[i]].real() > 0 ? 1 : -1);
    if (vote < 0)
      for (int j = half ? 514 : 0; j < (half ? N : 513); j++) eq_[j] = -eq_[j];
  }
  float pw = 0;
  for (int j = 0; j < N; j++) pw += LAY.scale[j] ? std::norm(eq_[j]) : 0.0f;
  pw /= LAY.n_scale;
  pow_avg_ = s == 0 ? pw : pow_avg_ + (pw - pow_avg_) / 64;
  const float sc = float(1 / std::sqrt(pow_avg_));
  // decisions (ofdm.decide), and per symbol: low-amplitude share over ofdm.DATA (frame_starts), inner-point share
  // over the cells every phase carries (picture_symbols), error to the nearest point (the status's evm)
  int low = 0, inner = 0;
  float err = 0;
  uint8_t q[N];
  for (int j = 0; j < N; j++) {
    const float re = eq_[j].real() * sc, im = eq_[j].imag() * sc;
    const int li = (re > -0.67f) + (re > 0) + (re > 0.67f), lq = (im > -0.67f) + (im > 0) + (im > 0.67f);
    q[j] = uint8_t(4 * li + lq);
    low += LAY.data[j] & (re * re + im * im < 0.64f);
    const bool a = LAY.all_data[j];
    inner += a & (li == 1 || li == 2) & (lq == 1 || lq == 2);
    const float er = re - std::copysign(std::abs(re) > 0.67f ? 0.894f : 0.447f, re), ei = im - std::copysign(std::abs(im) > 0.67f ? 0.894f : 0.447f, im);
    err += a ? er * er + ei * ei : 0.0f;
  }
  const int nd = LAY.n_data, na = LAY.n_all_data;
  const bool special = low < 0.1 * nd, picture = inner >= 0.1 * na;
  if (low > 0.1 * nd) {  // ofdm.py's constellation error: symbols with inner-ring points
    const double e = double(err) / na;
    evm_acc_ = have_evm_ ? evm_acc_ + (e - evm_acc_) / 256 : e;
    have_evm_ = true;
  }

  // frames: ofdm.frame_starts (a run of 13 QPSK-like symbols, the frame starts 3 before it), then the picture
  // symbols' cells, thumb.picture_symbols / stream_bits
  special_run_ = special ? special_run_ + 1 : 0;
  if (special_run_ == 13 && s >= 15) {
    if (in_frame_) dropped_++;
    in_frame_ = true;
    frame_start_ = s - 15;
    n_cells_ = 0;
  }
  if (!in_frame_ || s < frame_start_ + 17) return false;
  if (picture)
    for (int j = N - 1; j >= 0 && n_cells_ < STREAM; j--)
      if (DATA_CELL[ph][j]) cells_[n_cells_++] = LAY.g[q[j]] ^ LAY.g[XOR_PATTERN[ph][j]];
  if (s != frame_start_ + FRAME - 1) return false;
  in_frame_ = false;
  frames_++;
  last_frame_sym_ = s;
  return true;
}

Status FrontEnd::status() const {
  return {locked_, offset_hz_ + cfo_ + SP, drift_ / T * 1e6, have_evm_ ? 10 * std::log10(evm_acc_) : 0.0, frames_, dropped_};
}

}  // namespace hdz
