# Try the plugin on a Mac

For Macs with Apple silicon, macOS 12 or later. A build from a release is signed and notarized by Apple: skip step 3. A test build isn't,
so the Mac blocks it until you say it's fine there. The plugins still go by the names of the project they come from.

1. Unpack the zip.
2. In the Finder choose Go, Go to Folder, and enter `~/Library/Audio/Plug-Ins/VST3`. If the folder isn't there, make it. Copy
   `DelugeSynth.vst3` and `DelugeFX.vst3` into it.
3. Only for a test build: open Terminal, paste this line and press Return. It lets the Mac open these two plugins, and no others:

   ```sh
   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/DelugeSynth.vst3 ~/Library/Audio/Plug-Ins/VST3/DelugeFX.vst3
   ```

4. In Ableton Live open Settings, Plug-Ins, turn on "Use VST3 Plug-In System Folders", and press Rescan.
5. Put DelugeSynth on a MIDI track. Drag a file from `Presets` onto its window, or use Load XML, and play.

To remove it, delete the two files from that folder.
