# Try the plugin on a Mac

A test build for Macs with Apple silicon, macOS 12 or later. It hasn't been signed with Apple, so the Mac blocks it until you say
it's fine (step 3). The plugins still go by the names of the project they come from.

1. Unpack the zip.
2. In the Finder choose Go, Go to Folder, and enter `~/Library/Audio/Plug-Ins/VST3`. If the folder isn't there, make it. Copy
   `DelugeSynth.vst3` and `DelugeFX.vst3` into it.
3. Open Terminal, paste this line and press Return. It lets the Mac open these two plugins, and no others:

   ```sh
   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/DelugeSynth.vst3 ~/Library/Audio/Plug-Ins/VST3/DelugeFX.vst3
   ```

4. In Ableton Live open Settings, Plug-Ins, turn on "Use VST3 Plug-In System Folders", and press Rescan.
5. Put DelugeSynth on a MIDI track. Drag a file from `Presets` onto its window, or use Load XML, and play.

To remove it, delete the two files from that folder.
