# Discord Updater

Discord Updater is a small C program for Linux systems that checks the installed Discord version, compares it to the latest available `.deb` release, downloads an update when needed, installs it, and then starts Discord.

## Disclaimer

Users are responsible for verifying that any URLs configured in `src/config.h` are valid, trustworthy, and point to the expected Discord package or API endpoints before running the program. The creator is not responsible for any issues, damage, or other consequences caused by the program downloading or attempting to install content other than what the program was intended to retrieve.

## Requirements

This program is intended for Unix-like systems that use the `.deb` package format.

The following tools and libraries are required:

- `make`
- `gcc`
- `libcurl`
- `dpkg-query`
- `dpkg`
- `pkexec`
- `discord` available in `PATH`

## Installation

```console
$ git clone https://www.github.com/CG-Matt/discord-updater.git
$ cd discord-updater
$ make
```

The compiled binary will be written to `build/discord-updater`.

## Usage

Run the updater normally:

```console
./build/discord-updater
```

Check installed and available versions without downloading or installing anything:

```console
./build/discord-updater -c
```

## How It Works

When run normally, the program:

1. Reads the currently installed Discord version using `dpkg-query`.
2. Checks the latest available Discord `.deb` version from the configured download endpoint.
3. Downloads the package if a newer version is available.
4. Attempts to install the package using `pkexec dpkg -i`.
5. Starts Discord.

Temporary file paths, log file paths, and remote endpoints are configured in `src/config.h`.

## Notes

- If Discord is already up to date, no package is downloaded.
- The updater writes its log to the path defined by `LOG_FILE_PATH` in `src/config.h`.
- If you change values in `src/config.h`, rebuild the program with `make`.
- It is recommended not to auto-start Discord separately if this updater is being used as the startup entry.
