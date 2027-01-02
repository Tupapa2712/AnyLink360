# AnyLink 360 v6.2.0

**New: much faster internet, cloud gaming without a special mode, Google Stadia controllers, and many fixes you asked for.** Tested on one console, a JTAG. Keep a copy of your files before updating. [6.1.0](https://github.com/Tupapa2712/AnyLink360/releases/tag/v6.1.0) is still available.

## New since 6.1.0

**Faster internet**

| Speed test in the Manager, same console | Before | 6.2 |
|---|---|---|
| USB network cable adapter (RTL8153) | 24 Mbps with 6.1 | **130 to 152 Mbps** |
| 5 GHz Wi-Fi (AIC8800D80) | about 5 Mbps with 6.0 | **96 Mbps** |

- In real use, a 9 GB game download in GodStix takes about 30 minutes by 5 GHz Wi-Fi.
- Your results depend on your adapter, router and internet connection.
- The cable improvement is for downloads inside the Manager: updates, firmware and the speed test. The Wi-Fi improvement is for the whole console and every compatible adapter ([#100](https://github.com/Tupapa2712/AnyLink360/pull/100), by xegexa).

**Cloud gaming without a special mode**
- AnyLink now detects GodStix (also 2.0.0) and NexusPlay by itself, so Cloud Gaming Mode is gone from the Manager. If you had it on, 6.2 turns it off once.
- Tested with GodStix: a game opened with 5 GHz Wi-Fi and Bluetooth audio working at the same time.

**The console's clock sets itself**
- If the console loses power, it goes back to 2005 and updates fail with "Error 54". AnyLink now gets the time from the internet, by USB network cable, USB Wi-Fi or phone.
- You can also do it by hand with **Y** on the Speed Test screen.

**Manager**
- **Danish (Dansk)**: that makes 9 languages.
- Choose which dashboard opens when you leave the Manager: **Settings → DASHBOARD ON EXIT** ([#98](https://github.com/Tupapa2712/AnyLink360/pull/98), by xegexa).
- Vibration strength now goes up to 200 %.
- The PlayStation touchpad can be used as the Guide button. Set it in the button assignment screen, in the GUIDE row.

## Fixed

**Controllers**
- **Google Stadia** by Bluetooth: it connected without buttons, or kept moving to one side ([#76](https://github.com/Tupapa2712/AnyLink360/issues/76)).
- **Flydigi Vader 4 Pro** by Bluetooth, and its Switch mode: connected, but no buttons ([#38](https://github.com/Tupapa2712/AnyLink360/issues/38)). Other Bluetooth controllers with the same problem should improve too.
- **Wired Switch Pro style controllers** that kept disconnecting, such as the NexiGo NS32 ([#55](https://github.com/Tupapa2712/AnyLink360/issues/55), [#87](https://github.com/Tupapa2712/AnyLink360/pull/87), by AbrahamOro).
- Newer Bluetooth controllers that did not appear with some Bluetooth adapters (problem found by kartavkun, [#104](https://github.com/Tupapa2712/AnyLink360/pull/104)).
- PS4 and PS5 controllers should turn off about 5 seconds after the console, instead of 20. Very short vibrations are no longer lost ([#35](https://github.com/Tupapa2712/AnyLink360/issues/35)).
- Battery level of Bluetooth Low Energy controllers in the Guide panel.

**Sound**
- Bluetooth speakers and headphones that showed "Error" as soon as you tried to connect them ([#33](https://github.com/Tupapa2712/AnyLink360/issues/33)).

**Wi-Fi and adapters**
- "Wrong password" on 2.4 GHz networks when the password was right ([#101](https://github.com/Tupapa2712/AnyLink360/pull/101), by xegexa).
- 2.4 GHz networks that did not connect the first time ([#102](https://github.com/Tupapa2712/AnyLink360/pull/102), by xegexa).
- AIC8800D80 adapters that stayed in "storage mode" after restarting the console ([#38](https://github.com/Tupapa2712/AnyLink360/issues/38)).

**Manager**
- The last rows of the main menu did not light up ([#99](https://github.com/Tupapa2712/AnyLink360/pull/99), by xegexa).
- The Manager's own FTP refused every connection. It now works on port 2121 while the Manager is open, only from your home network.

**Lighter plugin:** it has more features and uses less memory: 52 KB free, compared with 8 KB in 6.1.

## Known problems

- Do not put a USB Wi-Fi adapter and a USB network cable adapter in the same pair of USB ports: in our test both disconnected. You only need one. If you want both plugged in, put one at the front and one at the back.
- If you turn Wi-Fi on for the first time, restart the console.
- With a USB network adapter, Aurora's FTP may not start when you turn the console on. Close Aurora and open it again.
- Bluetooth sound that is low or cuts out is not solved yet.
- With Realtek Wi-Fi, very old routers that only use 802.11b will no longer connect.
- The title of the Manager's install screen still says "v6.1". It is only the label.

Everything else works as in 6.1.0: see the [6.1 notes](https://github.com/Tupapa2712/AnyLink360/blob/main/RELEASE_NOTES_v6.1.md) and the [6.0 notes](https://github.com/Tupapa2712/AnyLink360/blob/main/RELEASE_NOTES_v6.0.md).

## Update

First copy to your PC: `launch.ini` (or `pploader.ini`), `AnyLink360.xex` and the `Apps\AnyLink 360` folder.

- **From 6.1 or 6.0:** open the Manager, go to **Settings → UPDATE (GITHUB) → UPDATE EVERYTHING** and restart. Or run `AnyLink360_Installer.exe` 6.2.
- **From 5.3 or earlier:** follow [these steps](README.md#update-from-53-or-earlier).
- **New install:** [instructions](README.md#install). Without internet, use `AnyLink360_Manager_v6.2.zip`.

**If something goes wrong:** use **Go back to the previous version**, in the installer or in the Manager's update screen. If the console does not start well, hold **LB + RB** while it starts, or remove the AnyLink line from `launch.ini` on your PC.

## Not tested yet

- ABadAvatar + XeUnshackle and Peer Pressure consoles.
- The fixes for Stadia, Vader 4 Pro, Switch Pro style controllers and Bluetooth speakers: we do not have those devices, so your test is the one that confirms them.
- Long game sessions with Wi-Fi or cloud gaming, and NexusPlay.

[Tell us](https://github.com/Tupapa2712/AnyLink360/issues) how it goes, with your console type and `AnyLink360.log`.

## Support and credits

☕ **https://ko-fi.com/tupapa2712**

Thank you to **xegexa** (Wi-Fi speed and fixes, dashboard on exit, menu), **AbrahamOro** (wired Switch Pro controllers), **kartavkun** (Bluetooth adapters), and everyone who sent reports and logs. Everyone else is in [CREDITS.md](CREDITS.md) and [docs/THIRD_PARTY_NOTICES.txt](docs/THIRD_PARTY_NOTICES.txt).
