package com.kepyurhd.app

import android.view.Surface

/** The native radio (native/jni/hdz_jni.cpp). */
object Native {
    init { System.loadLibrary("kepyurhd") }

    @JvmStatic external fun init(logPath: String)
    /** USB 2 -> 3 switch on this fd: "requested" means the adapter is re-enumerating now. */
    @JvmStatic external fun usb3Switch(fd: Int): String
    /** Blocking (~5 s). Returns "" on success, else a message. */
    @JvmStatic external fun open(fd: Int): String
    @JvmStatic external fun close()
    @JvmStatic external fun superspeed(): Boolean
    /** Scan R1..R8, then watch (the channel watched before if found, else the best). */
    @JvmStatic external fun scan()
    @JvmStatic external fun watch(hz: Double)
    /** Debug: gain from the next tune on: 999 = follows the signal (the default); 0..49 = fixed, dB; < 0 = the chip's AGC. */
    @JvmStatic external fun setGain(db: Double)
    /** Debug: 1 = antenna A alone, 2 = both of the adapter's antennas combined (the app's default). From the next watch on. */
    @JvmStatic external fun setAntennas(n: Int)
    /** Debug: the front-end thread kept on the fastest core: 1 always, 0 never, -1 when one core is the fastest (the default). */
    @JvmStatic external fun setPin(mode: Int)
    /** Debug: save the next [seconds] of watched IQ as [prefix].cs16 + .json. */
    @JvmStatic external fun record(seconds: Double, prefix: String)
    @JvmStatic external fun status(): String
    /** The watched VTX's OSD into [out] (2 + 53 * 20 shorts): columns, rows, then row by row the character code,
     *  + 256 for the second font page, 0 = empty. Returns a number that changes whenever the screen does. */
    @JvmStatic external fun osd(out: ShortArray): Int
    @JvmStatic external fun setSurface(surface: Surface?)
    @JvmStatic external fun log(msg: String)
}
