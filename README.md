# Speedhack-Windows
A minimal speedhack for Windows Games + GUI

This project is meant to be a light-weight replacement for CheatEngine Speedhack.

The project is open source and can be reviewed by anyone.

## Features
- Speedhack for increasing the gameplay speed
- Hotkeys for adjusting the speed
- Hotkeys for turning the speedhack on or off
- Regex to autohook to processes
- Light and Dark themes

## Limitations
This project may not reliably increase the speed of the **audio** of the game. Doing so would likely 
make the project more complex. If there is an easy way, it can be planned.

## Note
Due to the nature of how speedhack works, antiviruses can flag it as a **false-positive**. There is little 
to what I can do about it. And some might still flag it anyway. Windows smart screen may also give a warning 
as the binaries are unsigned.
If you are unsure (which is understandable), you can view the source code and compile it yourself -- the steps 
for which will be given below.

## Screenshots
<img width="563" height="622" alt="Screenshot 2026-12-18 151117" src="https://github.com/user-attachments/assets/162fba0d-7dfe-424c-9337-31f4f0886a5d" />


## How to Run?
- Download the compiled binary from the [releases section](https://github.com/alphaxleonidas/Speedhack-Windows/releases/latest) or build from [source](https://github.com/alphaxleonidas/Speedhack-Windows#build-from-source)
- Open the game
- Open `speedhack64gui.exe`. Make sure `speedhack64.dll` is in the same folder as `speedhack64gui.exe`.
- Select the game from the process list. Click `Attach`
- Enter any speed you like. Then click `Apply`
- You will see the game speed increase.

## How to run if the game is being run by a different user?
Why would someone need this?

Some sandboxes offer to run the game as a non-previleged (non-admin) user. 
This limits what a process can do. This is the behaviour seen in [Itch.io Windows App](https://itch.io/docs/itch/using/sandbox/windows.html). 
In order to fix that you have two options:

`Option 1`

Place the binaries in a folder accessible to the sandbox.

`Option 2`

Run the file (**speedhack64gui.exe**) as `Administrator`.

This would allow the binary to make the relevant changes for the speedhack to work.


## Build from Source

- Install `Msys MinGW64`
- Clone repo.
```
git clone https://github.com/alphaxleonidas/Speedhack-Windows.git
```
- `cd` into project directory
- Run `./build-windows.sh`
- It should build the desired binaries.

## Known Issues
In case of certain sandboxed games, this speedhack may not work. It will be debugged completely in the near future.
