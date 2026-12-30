<p align="center" width="100%"><img src="docs/logo.png" alt="Otto Matic"></p>
 
# Otto Matic

This is Pangea Software’s **Otto Matic** updated to run on modern platforms: macOS, Windows and Linux, plus Android, iOS/iPadOS and tvOS.

**Download current builds from this fork:** https://github.com/jm2/OttoMatic/releases

![Otto Matic screenshot](docs/screenshot.webp)

## The story 
 
The year is 1957 and a fleet of flying saucers from Planet X have come to Earth. These saucers are under the control of the evil Brain Aliens who are abducting helpless human beings to become slaves of The Giant Brain.
 
You are Otto Matic, the robot who is given the job of saving Earth from the clutches of The Giant Brain from Planet X. You must rescue as many humans as you can while defeating the Brain Aliens and all of their evil followers. Your mission will take you to strange and fantastic alien worlds which are often treacherous and will require Otto to perform amazing feats.

## About this update

Otto Matic was first released in 2001 as a "Carbon" app for Mac OS 9 and X. It came bundled with some Mac models of that era. The game was eventually ported to 32-bit Intel Macs, but it stopped working when macOS 10.15 discontinued 32-bit support, and with it, support for Carbon.

Pangea Software allowed me to update the original game to keep it running on today's major desktop platforms.

This update aims to be faithful to the original. Elements of the presentation and handling were slightly updated.

### About this fork

This repository builds on [Iliyas Jorio’s port](https://github.com/jorio/OttoMatic) and brings it in line with [this fork of Cro-Mag Rally](https://github.com/jm2/CroMagRally):

- Android (phones, tablets, Chromebooks and Android TV), iOS/iPadOS and tvOS builds, released as sideload builds.
- Touch controls on any touchscreen, desktop included. They’re styled after the game’s brass-and-glass infobar, appear when you touch the screen, and hide again when you pick up a keyboard, mouse or gamepad. Choose a fixed stick, a floating stick or arrows for movement, drag to swivel the camera, and tap menu items directly; see **Settings > Touch controls**.
- SDL 3 and a shader-based renderer shared by every platform.

### System requirements

- **Windows / Linux:** a GPU and driver with OpenGL 3.3 Core Profile
- **macOS:** macOS 12 or later (OpenGL 4.1 Core Profile)
- **Android:** Android 7.0 or later on a 64-bit device (arm64-v8a or x86_64) with OpenGL ES 3.0
- **iOS / tvOS:** iOS 13 / tvOS 13 or later. These builds are unsigned and must be re-signed (with AltStore, Sideloadly or your own Apple ID in Xcode) before they install.

### More documentation

- [BUILD](BUILD.md): how to build the game from source, run the tests, and make releases
- [CHANGELOG](CHANGELOG.md): version history
- [LICENSE](LICENSE.md) and [THIRD-PARTY LICENSES](THIRD-PARTY-LICENSES.md)
- [SECRETS](SECRETS.md): cheat codes!

## Credits

- Programming and Game Design: Brian Greenstone
- Art and Game Design: Duncan Knarr
- Music: Aleksander Dimitrijevic
- Additional programming: Iliyas Jorio

## License

Otto Matic is being re-released here (https://github.com/jorio/ottomatic) under the [CC BY-NC-SA 4.0 license](LICENSE.md) with permission from Pangea Software, Inc.

This fork is a derivative of that release and is distributed under the same license. Bundled third-party components keep their own licenses; see [THIRD-PARTY-LICENSES.md](THIRD-PARTY-LICENSES.md).

© 2001 Pangea Software, Inc. Otto Matic is a trademark of Pangea Software, Inc. Portions © 2021 Iliyas Jorio.

## Other Pangea game ports

If you like games by Pangea Software, you might enjoy my other ports:

- [Billy Frontier](https://github.com/jorio/BillyFrontier)
- [Bugdom](https://github.com/jorio/Bugdom)
- [Cro-Mag Rally](https://github.com/jorio/CroMagRally)
- [Mighty Mike (Power Pete)](https://github.com/jorio/MightyMike)
- [Nanosaur](https://github.com/jorio/Nanosaur)
- [Nanosaur II](https://github.com/jorio/Nanosaur2)
- [Otto Matic](https://github.com/jorio/OttoMatic)
