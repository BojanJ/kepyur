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
  int occupied[N], n_occupied = 0, hole[16], n_hole = 0;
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

int level(float v) { return (v > -0.67f) + (v > 0) + (v > 0.67f); }  // ofdm.decide, per axis
float level_value(int l) { static const float v[4] = {-0.894f, -0.447f, 0.447f, 0.894f}; return v[l]; }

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
    for (size_t i = 0; i < got; i++) ring_[(ny_ + i) & (RING - 1)] = rs_out_[i];
    ny_ += got;
    iq += 2 * n, pairs -= n;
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
  sym_in_ = sym_out_ = 0;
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
  cf rot = std::polar(1.0f, float(-nco_phase_));
  const cf step = std::polar(1.0f, float(-2 * M_PI * cfo_ / FS));
  for (int n = 0; n < N; n++, rot *= step) fft_buf_[n] = at(i + n) * rot;
  fft1024(fft_buf_.data());
  // window `frac - BACK` samples off the prefix's end: undo its phase ramp; then fftshift (bin j = carrier j - 513)
  const double ph = 2 * M_PI * (frac - BACK) / N;
  for (int j = 0; j < N; j++) {
    const int nat = (j + 512) & (N - 1), k = nat < N / 2 ? nat : nat - N;
    z[j] = fft_buf_[nat] * std::polar(1.0f, float(ph * k));
  }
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
    for (int j = 0; j < N; j++) e[j] = LAY.band[j] ? e[j] * std::polar(1.0f, float(-(c + g * carrier(j)))) : cf(0);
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
  for (int j = 0; j < N; j++) {
    if (!LAY.band[j]) continue;
    const float x = float(carrier(j) + 444) / 8;
    const int n = std::min(111, int(x));
    const float t = x - float(n), am = n < 111 ? amp_[n] + t * (amp_[n + 1] - amp_[n]) : amp_[n],
                ro = n < 111 ? rot_[n] + t * (rot_[n + 1] - rot_[n]) : rot_[n];
    eq_[j] = e1[j] / (am + 1e-30f) * std::polar(1.0f, -ro);
  }
  // the 180 degrees, by the continual pilots' signs, below and above the centre
  for (int half = 0; half < 2; half++) {
    int vote = 0;
    for (int i = half * 12; i < half * 12 + 12; i++) vote += PILOT_SIGNS[i] * (eq_[LAY.pil[i]].real() > 0 ? 1 : -1);
    if (vote < 0)
      for (int j = half ? 514 : 0; j < (half ? N : 513); j++) eq_[j] = -eq_[j];
  }
  double pw = 0;
  int np_ = 0;
  for (int j = 0; j < N; j++)
    if (LAY.scale[j]) pw += std::norm(eq_[j]), np_++;
  pw /= np_;
  pow_avg_ = s == 0 ? pw : pow_avg_ + (pw - pow_avg_) / 64;
  const float sc = float(1 / std::sqrt(pow_avg_));
  int low = 0, nd = 0, inner = 0, na = 0;
  double err = 0;
  uint8_t q[N];
  for (int j = 0; j < N; j++) {
    if (!LAY.band[j]) continue;
    const cf d = eq_[j] * sc;
    const int li = level(d.real()), lq = level(d.imag());
    q[j] = uint8_t(4 * li + lq);
    if (LAY.data[j]) low += std::abs(d) < 0.8f, nd++;
    if (LAY.all_data[j]) {
      inner += (li == 1 || li == 2) && (lq == 1 || lq == 2), na++;
      err += std::norm(d - cf(level_value(li), level_value(lq)));
    }
  }
  const bool special = low < 0.1 * nd, picture = inner >= 0.1 * na;
  if (low > 0.1 * nd) {  // ofdm.py's constellation error: symbols with inner-ring points
    const double e = err / na;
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
  return true;
}

Status FrontEnd::status() const {
  return {locked_, offset_hz_ + cfo_ + SP, drift_ / T * 1e6, have_evm_ ? 10 * std::log10(evm_acc_) : 0.0, frames_, dropped_};
}

}  // namespace hdz
