# WSDeckImporter quickstart

Turn a deck photo into a playable list, build a deck from scratch, or open a list someone sent you. This guide covers the Windows desktop app with V2 recognition and direct simulator export.

| What do you have? | Start here | What you need |
| --- | --- | --- |
| A photo or screenshot | [Identify cards from an image](#identify-cards-from-an-image) | Card database, detector, one V2 identifier and the matching FAISS index |
| A set or a deck idea | [Build a deck](#build-a-deck) | Local card database |
| A TXT file or deck code | [Import a deck](#import-a-deck) | Local card database |

[Export and share](#export-and-share) · [Simulator setup](#export-to-weiss-simulator) · [Tips and shortcuts](#tips-and-shortcuts) · [Troubleshooting](#troubleshooting)

## Install and start

1. Download the Windows application ZIP from [GitHub Releases](https://github.com/SamTheCoder777/WeissSchwarzDeckImporter/releases). Choose the packaged app, `app.zip`. GitHub’s **Source code** archives are for developers.
2. Extract the entire ZIP to a folder you can write to, such as `D:\Apps\WSDeckImporter`. Keep the executable, DLLs and subfolders together.
3. Run `WSDeckImporter.exe`. Stay connected while the app prepares its card database.
4. If the model manager opens, follow the [recognition setup](#set-up-recognition) for photo detection. If you’re here to build or import decks, you can close the manager and continue with the database.

Open **Settings → Dataset Maintenance**. Select **Local database** and check the status under **WSDeckImporter Local database**. If it says **Not installed**, click **Check for updates**. When prompted, close and reopen the app to install the download.

It should look like the bottom picture:
![Dataset Maint Settings](docs/quickstart-v2/dataset-maint.png)

The local database includes JP and EN cards and English translations for Japanese cards. The app checks for database updates at startup when at least three hours have passed since the last check. Artwork downloads as you view cards and is cached for later use.

> [!TIP]
> **Card Indexes** appears when you select **EncoreDecks** as the card data source. With **Local database**, one download covers the card details for all sets. **Faiss Indexes** supplies the separate visual data used to recognize cards in photos.

## Identify cards from an image

### Set up recognition
On first launch, you will see the model download manager:
![Dataset Maint Settings](docs/quickstart-v2/model-initial-download.png)

You can find the same manager in: **Settings → Model paths → Manage model downloads** after first launch.

1. Choose **one** V2 identifier from the dropdown. Both options identify cards in your selections, only difference is the file size and accuracy.
2. Download the selected identifier and click **Download both models**.
3. Go to **settings** and click **Load models** and wait for loading to finish.

| Identifier | download size | app ram usage | What to use |
| --- | --- | ---: | --- |
| INT8 | 300 MB | Less than 1GB | Less accurate on harder tasks but smaller download and less disk use. |
| FP32 | 300 MB | 1.2 GB to 1.6 GB | (Recomended if your hardware can handle it) Choose this for the full-precision model. |

> [!IMPORTANT]
> **Upgrading from pre v1.2.x?** Download a V2 identifier through the manager. Your currently downloaded identifier is not compatible with newer app version. You can delete older identifier model by going to **C:/Users/{username}/AppData/Roaming/WSDeckImporter/models/** in app settings and deleting files ending with **".onnx"** extension and does not have **"_v2"** in its file name.

### Choose the right set

1. In **Settings → Set Detect Language**, choose **JP** or **EN** to match the printed cards. For Japanese cards with English translations, choose **JP**.
![Set detect language](docs/quickstart-v2/set-detect-lang.png)
2. Open **Faiss Indexes**. Search by set name or the code before the slash. For example, search for `NIK` if you want to detect Nikke deck.
![Index download](docs/quickstart-v2/index-download.png)
3. Download the matching index, or update it if the page shows a compatibility warning. Click **Use** once the download finishes.
![Index use](docs/quickstart-v2/index-use.png)
4. Return to **Detection** and check the active set beside **Export**. You can switch between installed indexes here.
![Detection index check](docs/quickstart-v2/detection-index-check.png)
### Select the cards

1. Click **Open image** or paste a deck image with **Ctrl+V**.
2. Select **Auto Detect** and click inside each **unique** card. Check the outlines as you go.
3. Correct missed or overlapping selections with the tools below, then click **Detect**.

| Tool | How to use it |
| --- | --- |
| **Rectangle** | Drag from one corner to the opposite corner for a straight card. |
| **Polygon** | Click around the corners of a tilted card, then press **Enter**. |
| **Hand** | Select an existing outline or drag its points to adjust the crop. |
| **Undo** | Revert the last selection edit. *You can also do this with ctrl+z*|

![Blue outlines around cards selected in a deck photo](docs/quickDetectSelected.png)

> [!TIP]
> If the photo shows four identical copies, outline the clearest one once. After confirming it, set **Copies** to **×4**. Selecting all four and assigning four copies to each would count sixteen cards.

### Review and confirm

1. Choose a selection under **Cards on image**. Compare **Your crop** with **Top matches**.
![Detection result](docs/quickstart-v2/detection-results.png)
2. Press **Space** or click **the small card image** to inspect the artwork side by side. Press **Esc** to return.
![Compare a narrow crop from the photo with the proposed card artwork](docs/compare.png)
3. Click **Confirm** on the correct match. Set **Copies** for that selection. Clicking **Confirmed** again removes its confirmation.
4. Move through the remaining selections with **← / →** or **A / D**.

If the right card is missing, use **Find card** to search by name or code. 

![Find card](docs/quickstart-v2/find-card.png)


If you only know part of the card, use **Advanced search** to narrow the matches by level, cost, power, color, trait or ability text. Click **Clear** beside the active filter to broaden the results again.

![Advanced search](docs/quickstart-v2/advanced-search.png)

**Read the totals before exporting.** A header showing **21 selected · 21 confirmed · 50 cards** means you outlined 21 regions, confirmed every region and assigned 50 copies in total. If you export with unconfirmed selections, the app asks whether to skip them.

![Detection stats](docs/quickstart-v2/detection-stats.png)

### Review the whole deck

On the left of the app, open **Selected Gallery → Detected Cards**. Use **⋯** to change the display language, card size, grouping or sort order. To edit the list in Deck Builder, click **Copy to My Deck**.
![Copy to deck](docs/quickstart-v2/copy-to-deck.png)

> [!WARNING]
> **Copy to My Deck** replaces the active deck. Save it first or open a new deck tab with **Ctrl+T** in Deck Builder before copying. Your detected list stays available under **Detected Cards**.

## Build a deck

1. Open **Deck Builder** and choose **JP** or **EN**. Open the set picker and type a name or code.
2. Search by card name or ID. Click a card to read its details on the right.
3. Use **+** and **−** on a card or in its details to adjust the number of copies.
4. Click **View Deck** at the bottom to review the list. Click the deck name to rename it. Use **+** beside the deck tabs to start another deck.

![Deck Builder with the set picker, card grid, details panel and deck controls](docs/deckbuilder/deck-builder-overview.png)

**Search card effects.** Open **Filters**, enter a phrase in **Original or translated card text contains**, then click **Apply Filters**. The search checks both languages within the selected set. For example, combine `draw` with a minimum and maximum level of `0` to find level 0 cards whose text mentions drawing.

**Follow a card reference.** Click a colored name, trait or ability in the details panel. In the popup, choose **Current set** or **My deck**. Switch between **Name contains**, **Trait** and **Ability contains** to refine the match. Hover to preview a card or use **+ / −** to edit the deck directly.

![Related cards found by clicking the Groovy Mix ability in card text](docs/deckbuilder/text-search.png)

## Import a deck

Open **Selected Gallery → Import** and choose an option.

- **Open .txt in My Deck** accepts supported deck lists, including EncoreDecks and Enhanced Weiss Schwarz Simulator exports. The app looks up names using the card codes and quantities in the file.
- **Paste deck code** accepts a WSDeckImporter code. Paste the complete string, including the `WSDeckImporter/1:` prefix.

Imports go to **My Deck**, even when you start on **Detected Cards**. To keep another deck open alongside the import, create a new deck tab first.

## Export and share

Use **Export** in Detection, Selected Gallery or Deck Builder. In Selected Gallery, select the tab containing the list you want to export.

![Export options](docs/quickstart-v2/export-options.png)

| Choose | What you get |
| --- | --- |
| **Export .txt** | An editable deck list with one card code per copy. |
| **Export .png** | A single deck image grouped by level, with repeated copies side by side and climaxes at the bottom. Up to 50 cards. |
| **Copy deck code** | A compact code for another WSDeckImporter user. Available in Selected Gallery and Deck Builder for decks of 1–50 cards. |
| **Export to Simulator** | A reviewed TXT list saved directly into the simulator’s `Decks` folder. |

For a deck you want to edit later, save a TXT copy or keep the deck code. Use PNG for sharing the layout.

### Export to Weiss Simulator

1. Choose **Export → Export to Simulator**. If prompted, click **Open Settings** and browse to the simulator’s **root folder**. For example, if your cards are under `D:\weiss-sim\CardContent\Cards`, select `D:\weiss-sim`. Return to your deck and start the export again.
2. Enter a deck filename. The simulator uses this name in its deck list. If the name already exists, the exporter adds a suffix such as `(2)`.
3. Choose **Update now** when prompted to build or refresh the list of cards installed in the simulator.
4. In **Review simulator cards**, check **Required** rows first, then **Suggested** replacements. Select a row, search the simulator list, and compare the original and proposed artwork when available.

![Simulator code fix](docs/quickstart-v2/simulator-code-fix.png)

5. Click **Use selected card** to apply a replacement to all copies in that row. **Reset this row** restores the initial suggestion. Once every row has a match, click **Save deck**.

6. The deck is now selectable in the Enhanced Weiss Schwarz simulator

![Simulator exported](docs/quickstart-v2/sim-exported.png)

## Tips and shortcuts

| While using | Shortcut | Action |
| --- | --- | --- |
| Detection | **Ctrl+V** | Paste a copied image. |
| Detection | **Mouse wheel** / **middle-button drag** | Zoom / pan across the photo. |
| Results | **Space** / **Esc** | Open / close the comparison. |
| Results | **← / →** or **A / D** | Move between selections. |
| Deck Builder | **Ctrl+T** / **Ctrl+W** | Open / close a deck tab. |

- **Foil or overlapping cards** — Pick the copy with the least glare. Keep nearby artwork out of the crop. If the card is sideways, rotate the crop before trying again.
- **Mixed sets** — Confirm the cards from the current index, switch to the next installed index and click **Detect** again. Detection skips confirmed selections.
- **Faster startup for deck building** — In **Settings → Model paths**, turn off **Load recognition models automatically at startup**. Opening or pasting an image can load them when needed.

## Troubleshooting

| Symptom | What to try |
| --- | --- |
| Windows reports a missing `VCRUNTIME` or `MSVCP` DLL | Install the [Microsoft Visual C++ x64 Redistributable](https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist?view=msvc-170) and reopen the app. |
| The app asks for a V2 identifier | Open **Manage model downloads**, choose INT8 or FP32, download it and check the selected identifier path. |
| **Index required**, an orange warning, or results from the wrong set | Check **Set Detect Language**, then open **Faiss Indexes → Check for updates**. Update the affected set and click **Use**. Verify the active set in Detection. |
| **All selected cards are already confirmed** | Click **Confirmed** on the match you want to revisit, then run **Detect** again. |
| The exported list is empty or short | Compare **selected** with **confirmed**. Confirm missing matches and check **Copies**. In Selected Gallery, check which tab is active. |
| A set is missing or appears unmapped | Check the local database status, finish any pending restart, then click **Reload** in Deck Builder after the set list updates. |
| Artwork is blank or PNG export fails | Check your connection and open the affected card to load its artwork. Restart the app. Use **Clear cache** in Settings only if broken images or details persist. |
| An update button shows a countdown | Wait for the displayed cooldown to expire. Manual local database checks are limited to once every 15 minutes. |
| The simulator is missing a newly added card | Update the simulator’s card content, then use **Refresh cards** in Settings. If the code is still missing, choose an available replacement during review. |
| **Save deck** is disabled during simulator review | Resolve every **Required** row. Highlighting a result previews it. Click **Use selected card** to apply it. |
