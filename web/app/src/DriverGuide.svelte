<script>
  // The adapter's one-time driver setup (Windows: WinUSB with Zadig; Linux: a udev rule; macOS: nothing)
  import Sheet from './widgets/Sheet.svelte';
  let { onback } = $props();
</script>

<Sheet title="Set up the adapter (once)" {onback}>
  <div class="guide">
    <p>A browser can only use a USB device that has Microsoft's generic <b>WinUSB</b> driver. Windows gives the
    adapter its Wi-Fi driver, so swap it once with <b>Zadig</b>:</p>
    <ol>
    <li>Plug in the adapter and download <a href="https://zadig.akeo.ie/" target="_blank" rel="noopener">Zadig</a>.</li>
    <li>Run it and turn on <b>Options → List All Devices</b>.</li>
    <li>Pick the adapter from the list (the T4U v3 shows as <b>802.11ac NIC</b>). Check that the USB ID reads
    <b>2357 0115</b> (T4U v3), <b>2357 012D</b> (T3U) or <b>2357 0138</b> (T3U Plus).</li>
    <li>Choose <b>WinUSB</b> as the target driver and click <b>Replace Driver</b> (or Install Driver).</li>
    <li>Come back here and click <b>Connect</b>. Close other programs that use the adapter first.</li>
    </ol>
    <p class="small dim">After this the adapter no longer works as a normal Wi-Fi adapter on this PC. To undo it, open
    Device Manager, uninstall the device (with its driver) and replug it. OpenIPC's
    <a href="https://docs.openipc.org/use-cases/fpv/net-cards/rtl8812au/" target="_blank" rel="noopener">adapter notes</a>
    show the same Zadig steps for other Realtek adapters.</p>
    <h3>Linux</h3>
    <p class="small">Keep the kernel driver off the card and let your user open it:
    <code>sudo modprobe -r rtw88_8822bu</code> (or blacklist <code>rtw88_8822bu</code>), and a udev rule such as
    <code>{'SUBSYSTEM=="usb", ATTR{idVendor}=="2357", ATTR{idProduct}=="0115|012d|0138", MODE="0666"'}</code>.</p>
    <h3>macOS</h3>
    <p class="small">Nothing to set up.</p>
  </div>
</Sheet>

<style>
  .guide { overflow-y: auto; padding: 12px 24px 24px; max-width: 760px; font: 400 15px/1.45 var(--sans); color: var(--text2); }
  .guide :global(b) { color: var(--text); font-weight: 600; }
  .guide :global(a) { color: var(--accent); }
  .guide :global(h3) { font: 600 16px var(--sans); color: var(--text); margin: 24px 0 6px; }
  .guide :global(code) { font: 400 13px var(--mono); color: var(--text); background: var(--raised); padding: 1px 5px; border-radius: 4px; overflow-wrap: anywhere; }
  .guide :global(.small) { font-size: 13px; }
  .guide :global(.dim) { color: var(--text3); }
  .guide :global(li) { margin: 4px 0; }
</style>
