
## 🎮 Game Preview
[![Flight Game Preview](preview.png)](https://legotronics.github.io/Flight_Game_Gyroscope/)
[![Live Demo](https://img.shields.io/badge/Play-Live%20Demo-blue?style=for-the-badge)](https://legotronics.github.io/Flight_Game_Gyroscope/)

# ESP32 Plane Game

A tilt-controlled plane game. An ESP32-C3 reads an MPU6050 motion sensor, works out pitch and roll, and sends the angles to a browser game over **Wi-Fi** or **USB**. Tilt the board to fly through the gaps between Minecraft-style dirt-block stacks.

## Features

- Two connection modes, chosen in the game: **Wi-Fi** (no cable needed) or **USB** (Web Serial)
- Wi-Fi tilt data served at `http://planegame.local/tilt`, with the IP address printed as a backup
- Keyboard mode for testing without hardware
- Smooth climb and dive with gravity, and a nose that tilts gently with the plane
- Minecraft-style block obstacles with grass tops; fly through the gap to score
- Drifting clouds, a spinning propeller, and a saved best score
- Everything freezes on crash, so the scene stops with the "Crashed!" message

## Hardware

| Part | Notes |
|------|-------|
| ESP32-C3 board | Any C3 board with GPIO8 and GPIO9 free |
| MPU6050 module (GY-521) | 6-axis gyro and accelerometer, I2C |
| Jumper wires | Female-to-male or male-to-male, depending on your board |
| Power source | 5V charger (1A or more) or power bank for portable play |

The firmware checks the sensor's ID (`WHO_AM_I` = `0x68`). Modules that are not MPU6050 will stop with a `MPU6050 not found` message.

## Wiring

| MPU6050 pin | ESP32-C3 pin |
|-------------|--------------|
| VCC | 3.3V |
| GND | GND |
| SDA | GPIO8 |
| SCL | GPIO9 |
| AD0 | GND (I2C address 0x68) |

Check your board's pinout, because pin labels vary between boards.

## Firmware

The firmware is `Flight_Game_Gyroscope.ino` (Arduino IDE).

### Setup

1. Install the **esp32** board package by Espressif in Boards Manager.
2. Select **ESP32C3 Dev Module** (or your board's name).
3. Set **Tools > USB CDC On Boot > Enabled**.
4. Fill in your Wi-Fi details:
   ```cpp
   const char* WIFI_SSID     = "YOUR_WIFI_NAME";
   const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";
   ```
   Use a **2.4 GHz** network with **WPA2-PSK**. ESP32-C3 does not support 5 GHz or WPA3-only networks.
5. Upload the sketch.


### Connection options

```cpp
const bool USE_WIFI   = true;    // serve tilt over Wi-Fi (game: ESP32 (Wi-Fi))
const bool USE_SERIAL = true;    // print tilt over USB  (game: ESP32 (Web Serial))
```

Both can be on at the same time. Set `USE_SERIAL` to `false` if you only want boot messages in Serial Monitor.

### Tuning

| Constant | Purpose |
|----------|---------|
| `PITCH_SIGN` | Set to `-1.0f` if nose-up reads negative |
| `ROLL_SIGN` | Set to `-1.0f` if tilting right reads negative (the value that works with this game is `-1.0f`) |
| `SWAP_AXES` | `true` sends pitch as the first number and roll as the second, matching the game |
| `DEAD_ZONE` | Ignores small jitter, in degrees |
| `FILTER_GYRO_WEIGHT` | Balance of the complementary filter (higher trusts the gyro more) |

### Output format

The board serves its latest reading at `http://planegame.local/tilt` as plain text:

```
-1.8,4.0
```

The first number is pitch (nose up is positive) and the second is roll (right is positive). The same line is printed on USB when `USE_SERIAL` is `true`.

### Boot messages

Open Serial Monitor at 115200 baud and press **RESET**. A normal start looks like this:

```
=== ESP32 Plane Game boot ===
Connecting to Wi-Fi.......
Wi-Fi connected...
mDNS ready: http://planegame.local/tilt
ESP32 IP (backup): 192.168.x.x
Calibrating - keep the board still
Ready. In the game, enter planegame.local
```

## Running the game

The game is in `plane_game.html`. Browsers can block local-network requests from files opened directly, so serve the folder locally.

1. Open a terminal in the folder that contains `plane_game2.html` and run:
   ```
   python -m http.server 8000
   ```
2. Open `http://localhost:8000/plane_game2.html` in Chrome or Edge.
3. Choose an input mode:
   - **Keyboard (test):** arrow keys steer.
   - **ESP32 (Web Serial):** connect with USB, then choose the board's COM port. Close Serial Monitor first, because only one program can use the port.
   - **ESP32 (Wi-Fi):** type `planegame.local` (or the backup IP from Serial Monitor) in the box, then click **Connect**.
4. Click **Start**.

Keep the terminal open while playing. Closing it stops the server.

### Game settings

These constants are at the top of the game script:

| Constant | Purpose |
|----------|---------|
| `PITCH_FULL_SCALE` | Tilt in degrees for full climb or dive. Higher means less sensitive (15 works well) |
| `ROLL_FULL_SCALE` | Tilt in degrees for full left or right |
| `CLIMB_SPEED` | Climb speed per unit of pitch |
| `GRAVITY` | Downward pull when level |
| `GAP` | Vertical gap between block stacks, in pixels |
| `SPAWN_EVERY` | Seconds between obstacles |

## Troubleshooting

**Serial Monitor shows `Wi-Fi failed` with reason code 2**
- Use a 2.4 GHz network with WPA2-PSK.
- Power the board from a charger or power bank. A weak USB port can cause connection drops.

**`planegame.local` cannot be found**
- Windows does not always resolve `.local` names, even with Bonjour installed. Use the backup IP from Serial Monitor instead.
- Public Wi-Fi, office networks, and some phone hotspots block mDNS.

**Game shows `Wi-Fi read failed`**
- Open `http://<board-ip>/tilt` in a browser. If numbers appear, the board works and the issue is in the browser.
- Make sure the computer and board are on the same network.
- Serve the game from `localhost` as described above.

**Board keeps disconnecting from the computer**
- Use a data cable, not a charge-only cable, and connect directly to the computer, not through a hub.
- Hold **BOOT**, press and release **RESET**, release **BOOT**, then upload.

**Pitch or roll reads backwards**
- Change `PITCH_SIGN` or `ROLL_SIGN` in the firmware and upload again.

**Plane climbs too fast or too slowly**
- Adjust `PITCH_FULL_SCALE` in the game. Higher values make the plane less sensitive.

## Project history

- **Sensor identification:** the module was first assumed to be a GY-BMI160. A register test showed it was an MPU6050 (WHO_AM_I `0x68`), so the firmware was rewritten for that chip.
- **Wi-Fi connection:** early attempts failed with reason code 2. Switching to a 2.4 GHz WPA2 network and a lower Wi-Fi transmit power fixed it.
- **Connection modes:** the firmware now serves both Wi-Fi and USB, and the game lets you pick either.
- **Naming:** the board announces itself as `planegame.local` with mDNS, with the IP address kept as a fallback.
- **Gameplay:** the plane's movement is smoothed, the plane falls gently when level, obstacles are block stacks, and the scene freezes after a crash.

## Project structure

```
Flight_game_gyro_WiFi/
├── Flight_Game_Gyroscope.ino   # ESP32-C3 firmware
├── plane_game2.html             # browser game
├── README.md                   # documentation (English)
└── wiring.png                # wiring diagram
```

## 🛠️ Hardware Reference
<table>
  <tr>
    <td align="center">
      <img src="hardware/photos/assembled_front.jpg" width="220">
      <br>Front view
    </td>
    <td align="center">
      <img src="hardware/photos/assembled_side.jpg" width="220">
      <br>Side view
    </td>
    <td align="center">
      <img src="hardware/photos/assembled_top.jpg" width="220">
      <br>Top view
    </td>
  </tr>
</table>

## License
Free to use and modify for personal and educational projects.
