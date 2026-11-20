# kepyur-hd environment (same nixpkgs pin as ../kepyur): the Python spike, the native decoder and the Android app.
#   nix-shell --run 'python3 spike/analyze.py ...'
#   nix-shell --run 'cmake -S native -B native/build -DCMAKE_BUILD_TYPE=Release && cmake --build native/build -j'
#   nix-shell --run scripts/build-android.sh
let
  nixpkgs = fetchTarball {
    url = "https://github.com/NixOS/nixpkgs/archive/b5d476ea3060e8e5a804609137458c695a90fc0e.tar.gz";
    sha256 = "0bcj93n4sxr8sfd72g7fkxkw2yvi94022341vlampwyjvrlb9zpv";
  };
  pkgs = import nixpkgs {
    config.allowUnfree = true;
    config.android_sdk.accept_license = true;
  };
  ndkVersion = "28.2.13676358";
  android = pkgs.androidenv.composeAndroidPackages {
    platformVersions = [ "35" ];
    buildToolsVersions = [ "35.0.1" ];
    includeNDK = true;
    ndkVersions = [ ndkVersion ];
    cmakeVersions = [ "3.31.6" ];
    includeEmulator = false;
    includeSystemImages = false;
  };
  sdk = android.androidsdk;
  # wifi-sdr assembles the 8812BU's on-chip streamer (MIPS16e2) at build time; unwrapped binutils only (as kepyur)
  mips = pkgs.pkgsCross.mipsel-linux-gnu.buildPackages.binutils-unwrapped;
in
pkgs.mkShell {
  packages = [
    (pkgs.python3.withPackages (ps: [ ps.numpy ps.matplotlib ]))
    pkgs.cmake pkgs.gcc pkgs.gnumake pkgs.ninja pkgs.pkg-config pkgs.xxd mips
    sdk pkgs.jdk17 pkgs.gradle pkgs.libusb1
  ];
  ANDROID_HOME = "${sdk}/libexec/android-sdk";
  ANDROID_SDK_ROOT = "${sdk}/libexec/android-sdk";
  ANDROID_NDK_ROOT = "${sdk}/libexec/android-sdk/ndk/${ndkVersion}";
  KEPYUR_NDK_VERSION = ndkVersion;
  JAVA_HOME = "${pkgs.jdk17}";
  # aapt2 from Maven is a dynamically linked binary that NixOS cannot run; use the SDK's
  GRADLE_OPTS = "-Dorg.gradle.project.android.aapt2FromMavenOverride=${sdk}/libexec/android-sdk/build-tools/35.0.1/aapt2";
  KEPYUR_MIPS_PREFIX = "${mips}/bin/mipsel-unknown-linux-gnu-";
}
