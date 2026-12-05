# Tomb Raider: deployed gallery version

This branch captures the six-target Beagle game and touchscreen used for the physical gallery. It is based on `UI_Testing`; the partner's existing branches remain unchanged.

The C game provides four 60-second modes, scores two players, controls the target LEDs through the USB-connected Arduino, and runs the coffin servo. The Python server provides the fullscreen touchscreen and saved per-sound volume controls. The physical volume encoder uses GPIO5 and GPIO13.

The Player 2 gun sketch is `ArduinoDrivers/gun_sketch/gun_sketch.ino/gun_sketch.ino.ino`. `ArduinoDrivers/nano_gun_player1/nano_gun_player1.ino` uses the same sketch with the Player 1 packet. Both use an ATmega328P Nano, IR output D9, trigger D2 to ground, and Arduino-IRremote 4.4.1. The Player 1 firmware was verified over USB; its battery power connection still needs troubleshooting.

## Starting the deployed Beagle setup

The staged installation used for testing is `/home/nicholas/laser-gallery-ui-stage`. In that directory, run `./run-game.sh` for a manual start. The boot installer is `sudo ./SetUps/install-autostart.sh`; it installs and enables `laser-gallery.service`, which starts the server, HDMI kiosk, and fullscreen helper. The current service and launcher contain the deployed username, stage path, USB audio card name, and Arduino serial ID; update those for a different board. The USB audio device must be connected for audio playback, and the Arduino must be connected for target LEDs.

The build stages the executable, WAV files, setup scripts, UI, and `run-game.sh`. Deploying to another Beagle also requires the compatible libgpiod 2 runtime in its `lib` directory and the board's servo PWM setup.

---

# ENSC_351_LaserGallery

## Mummy Shootout HDMI kiosk

Connect the display's power, HDMI, and its USB touch data cable. The Beagle's graphical session supplies the HDMI picture and passes USB touch input to the kiosk browser. Use Python 3 and Chromium or Firefox ESR. On a console-only Debian image, install Cage with `sudo apt install cage` and log in as your normal user on the local HDMI text console. The launcher uses Cage with logind and allows VT switching with Ctrl+Alt+F2.

From the Beagle desktop terminal or local HDMI text console, enter the staged game directory. The default is `$HOME/public/ENSC351_PROJECT_STAGE`. CMake's `LASER_GALLERY_DEPLOY_DIR` setting can select another directory.

```sh
./SetUps/SerialSetup.sh
./ENSC351_GALLERY
```

The hardware setup command exports the servo PWM. The game executable opens the kiosk. Tap **Play** to start a round, **Play Again** to replay, or **Main Menu** from the results. **End Current Game** in the settings dialog finishes the round and lets the servo close before showing results. Both players' scores and the current target or inter-target countdown come from the C game. The UI and artwork are adapted from the [MummyShooter repo](https://github.com/JamaicanBacn/MummyShooter/tree/f5aef041078082cbfe177a4eb012ea33f6320daa).

To open the kiosk at desktop login, use the staged `ENSC351_GALLERY` executable as the desktop startup command after configuring PWM for the servo. If the board starts the original MummyShooter kiosk at login, update that startup command so the Laser Gallery kiosk can use port 8080.

To run a round from a terminal, use `./ENSC351_GALLERY --play` from the staged directory. For browser development, run `python3 scoreboard/server.py` there and open `http://127.0.0.1:8080`. The HTTP server and C game control socket use loopback.

## Volume encoder

Wire the two rotary channels to unused Beagle header pins as follows.

| Encoder | Beagle header | GPIO line |
| --- | --- | --- |
| CLK | Pin 29 (GPIO5) | `/dev/gpiochip2`, offset 15 |
| DT | Pin 33 (GPIO13) | `/dev/gpiochip2`, offset 18 |
| Common/GND | Ground (for example, pin 30) | |

The inputs use pull-ups. Use 3.3 V logic if your encoder module needs a supply. Clockwise turns raise the volume by five percentage points per full detent. Swap CLK and DT if the knob direction is reversed.

The game uses the ALSA default card. For the USB adapter, configure both playback and mixer defaults in `~/.asoundrc` under the game user's account. When an ALSA playback volume control is available, the knob adjusts it. It adjusts the game's own audio level on devices without a playback volume control.
