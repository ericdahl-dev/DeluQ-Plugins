# Try the plugins on a Mac

For Macs with Apple silicon, macOS 12 or later. A build from a release is signed and notarized by Apple: skip step 3. A test build isn't,
so the Mac blocks it until you say it's fine there. It installs beside
DelugeSynth and DelugeFX, another developer's plugins, and doesn't touch them.

1. Unpack the zip.
2. In the Finder choose Go, Go to Folder, and enter `~/Library/Audio/Plug-Ins/VST3`. If the folder isn't there, make it. Copy
   `DeluQ.vst3` and `DeluQ Space.vst3` into it.
3. Only for a test build: open Terminal, paste this line and press Return. It lets the Mac open these two plugins, and no other:

   ```sh
   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/DeluQ.vst3 ~/Library/Audio/Plug-Ins/VST3/"DeluQ Space.vst3"
   ```

4. In Ableton Live open Settings, Plug-Ins, turn on "Use VST3 Plug-In System Folders", and press Rescan.
5. Put DeluQ on a MIDI track and play. Choose a synth at the top of its window and a preset beside it, or drop a DeluQ
   preset file on the window. Its eight controls are Knob 1 to Knob 8 in Live, for automation and mapping.
6. DeluQ Space is an effect: put it on a return track, choose REVERB or HAZE as its Effect, and turn up a track's send.

Click About in DeluQ's window to see which version is playing and include that number when you report a problem.

To remove them, delete the two files from that folder.
