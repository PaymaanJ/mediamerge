# MediaMerge v1

Merge the photos and videos from several folders or devices into one new folder, without duplicates.
C++17, with a command-line tool and a GTK 3 GUI, for Linux Mint. Author: Paymaan Jafari.

## Build

    sudo apt install build-essential pkg-config libgtk-3-dev
    make

## Use

    ./mediamerge-gui_v1
    ./mediamerge_v1 --dry-run SOURCE1 SOURCE2 -o DEST   # preview
    ./mediamerge_v1 SOURCE1 SOURCE2 -o DEST             # merge
    ./mediamerge_v1 --version

`--all` also copies files that are not images or videos.

## Behaviour

- Sources are only read. DEST must be new or empty and outside all sources.
- Duplicates are files with identical content (SHA-256). The first source wins.
- Folder structure, filenames, modification and access times are kept. Creation (birth) time is not.
- Different files with the same path go to `_conflicts/sourceN/`.
- Every copy is verified. The report is saved beside DEST.

## Limitations

No look-alike (resized or re-encoded) detection. All sources must be mounted at once.

## License

MIT
