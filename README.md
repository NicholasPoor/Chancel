# Chancel

Run your church's big screen from your laptop. Chancel puts lyrics, Bible verses, notes and video on the projector, while you see every slide and what comes next. It works without the internet; only the NIV and other online Bibles need it, with a free key of your own.

**[Go to the download page](https://nicholaspoor.github.io/Chancel/)**

![The Chancel window, with the song Amazing Grace open and its first slide live](docs/img/app.webp)

## Download version 1.1.0

| Your computer | File |
| --- | --- |
| Windows 10 or 11, 64-bit | [Chancel-1.1.0-Windows-Setup.zip](https://github.com/NicholasPoor/Chancel/releases/download/v1.1.0/Chancel-1.1.0-Windows-Setup.zip) |
| Mac with an Apple chip (M1 or later), macOS 13 or later | [Chancel-1.1.0-Mac-Apple-Silicon.zip](https://github.com/NicholasPoor/Chancel/releases/download/v1.1.0/Chancel-1.1.0-Mac-Apple-Silicon.zip) |
| Mac with an Intel chip, macOS 13 or later | [Chancel-1.1.0-Mac-Intel.zip](https://github.com/NicholasPoor/Chancel/releases/download/v1.1.0/Chancel-1.1.0-Mac-Intel.zip) |

Already have Chancel? Install the new version the same way. It replaces the old one and keeps your songs and settings. On a Mac, choose **Replace** when it asks.

## The first time you open it

Your computer will show a warning, because Chancel isn't registered with Microsoft or Apple yet.

- **Windows:** right-click the zip, choose **Extract All**, and open the installer inside. If you see "Windows protected your PC", choose **More info**, then **Run anyway**. Computers with Smart App Control switched on can't install it yet.
- **Mac:** drag Chancel into Applications and open it. When your Mac says it can't check the app, choose **Done** or **Cancel**. Then go to **System Settings > Privacy & Security** and choose **Open Anyway**.

## Good to know

- Chancel is new. Run through a whole service on your own computer and projector before you rely on it.
- In version 1.1.0, recordings made on Windows can come out smaller than full HD and slightly the wrong shape. The next version fixes this.
- Your songs and media stay on your computer: in `%APPDATA%\Chancel` on Windows, and `~/Library/Application Support/Chancel` on a Mac. Uninstalling leaves them alone.
- To check a download, compare its SHA-256 fingerprint with the `SHA256SUMS` file on the [releases page](https://github.com/NicholasPoor/Chancel/releases). For Windows, check the installer inside the zip.
- Fonts, Bible texts and other open work inside the app are listed in [docs/credits.txt](docs/credits.txt).

This repository holds the download page, the released files, and an automatic check that installs each download on real Windows and Mac computers and uses it.
