# Quiet Popups

A save with vehicles from a mod that is no longer installed, or not updated yet, opens one "Invalid vehicle type" pop-up per vehicle every time it loads. With a big fleet that is dozens of clicks. Quiet Popups closes them for you. Every other message is shown as before.

## What you get

- The "Invalid vehicle type" and "This vehicle type is not supported" pop-ups close by themselves.
- Other pop-ups are left alone.
- Your own phrases: add the text of any other pop-up you don't want to see.

## Good to know

The vehicles themselves are still missing: the plugin only stops the pop-ups. Reinstall the mod they came from to get them back.

Works on Motor Town 0.7.21.

## Install

Needs [Plugin Loader](https://github.com/qxZap/mt-plugin-loader) (`version.dll`) in
`MotorTown\Binaries\Win64\`. Put `mt_plugin_QuietPopups.dll` in `MotorTown\Binaries\Win64\plugins\`.

Settings are in MotorTown\Binaries\Win64\plugins\quiet_popups.ini, created on first launch. To set your own phrases, add a [QuietPopups] section with a Words line: it lists the phrases that close a pop-up, separated by |, any case (default: invalid vehicle|vehicle type is not supported). Disabled=1 under [General] turns the plugin off.

## Build

`build.bat` (MSVC 2022, x64) writes `out\mt_plugin_QuietPopups.dll`.
