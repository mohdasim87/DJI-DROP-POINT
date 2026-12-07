# Working notes for agents

## Rebuilding the customer PDFs and ZIP

All commands run from the repo root. `<LOGDIR>` is the directory holding
the downloaded CI artifacts; the PDF builders read
`<LOGDIR>/install-logs/install-m4t.log` and
`<LOGDIR>/install-logs/install-m400.log` (download the run's artifacts
with `gh api` / `gh run download` into a fresh directory — the file names
must carry the current build's `+g<hash>`).

Requires: `build-h2` built (`cmake --build build-h2 --config Release`)
and Microsoft Edge (headless print-to-pdf).

```bat
:: Setup Manual  ->  docs/DropPoint-Setup-Manual.pdf
python tools\make_manual_pdf.py --install-logs <LOGDIR>

:: How-To guide  ->  docs/DropPoint-How-To.pdf
python tools\make_howto_pdf.py --install-logs <LOGDIR>

:: Step-by-step guide  ->  docs/DropPoint-Step-by-Step-Guide.pdf
python tools\make_manual_pdf.py --install-logs <LOGDIR> ^
    --md docs/STEP-BY-STEP.md ^
    --out docs/DropPoint-Step-by-Step-Guide.pdf ^
    --title "Step-by-step setup guide — Matrice 4T and Matrice 400" ^
    --warn "Complete the bench-test step in your guide before the first flight." ^
    --footer "DropPoint Step-by-Step Guide" ^
    --newpage-h2 "^(?!Pick your guide)" ^
    --newpage-h3 "^Step B4 — Connect" ^
    --check-against docs/SETUP-MANUAL.md
```

Product brief (`docs/DropPoint-Product-Brief.pdf`, must stay 2 pages) —
headless Edge on `docs/brief/brief.html` (absolute paths, throwaway
profile so a running Edge cannot swallow the job):

```bat
"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe" ^
    --headless=new --disable-gpu --user-data-dir=%TEMP%\dp-edge-profile ^
    --no-first-run --disable-extensions ^
    "--print-to-pdf=D:\DJI Payload\droppoint\docs\DropPoint-Product-Brief.pdf" ^
    --no-pdf-header-footer ^
    "file:///D:/DJI%20Payload/droppoint/docs/brief/brief.html"
```

Customer ZIPs (`dist/DropPoint-Customer_<version>.zip` plus the two
per-aircraft `DropPoint-Matrice-*_<version>.zip`); `<DEBDIR>` is a
directory containing the two `*_arm64.deb` files for the current build
and `--sight-mp4` points at the CI `sight-stream` artifact's
`hover.h264.mp4` (goes into each zip's `preview/`):

```bat
python tools\make_customer_zip.py --dist <DEBDIR> --out dist ^
    --sight-mp4 <path-to>\hover.h264.mp4
```

`tools/make_manual_pdf.py --draft` substitutes CAPTURE PENDING boxes when
install logs or the build are missing; the step-by-step guide's
`--check-against` enforces that every fenced command and backticked value
is taken verbatim from the Setup Manual.
