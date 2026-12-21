# 🗂️ FileExplorer3DS

🎮 **Platform:** Nintendo 3DS / 2DS | 💻 **Language:** C / citro2d / quirc | 📦 **Format:** `.cia`

**FileExplorer3DS** is an SD card file manager, text viewer, and FBI-style camera QR Code scanner for the Nintendo 3DS. Browse your SD card, read text files, and scan QR codes to download files directly to any folder over Wi-Fi!

---

## ✨ Features

* **SD Card Browser (`sdmc:/`):** Navigate directories, check file sizes, and delete unwanted files using D-Pad or touch controls.
* **Built-In Text Viewer:** Open and read `.txt`, `.cfg`, `.ini`, and `.log` files right on the top screen (`400×240`).
* **FBI-Style Camera QR Scanner (`quirc`):** Live rear camera viewfinder with automatic QR decoding — download linked files straight into your current SD folder or save decoded text as `qr_scan.txt`.
* **Stylish Pixel Art Icon & Custom Jingle** on the 3DS HOME Menu.
* Runs at **60 FPS** on both Old 3DS/2DS and New 3DS/2DS.

---

## 🎮 Controls

| Input | Action |
| :--- | :--- |
| **D-Pad (⬆️ / ⬇️)** | Scroll through files and folders |
| **A** or **OPEN / READ** | Open selected folder or read text file |
| **B** or **BACK (..)** | Go to parent folder / close file |
| **QR SCANNER** | Launch the live camera QR Code scanner |
| **DELETE FILE** | Delete the selected file from SD card |
| **Start** | Exit to HOME Menu |

---

## 📥 Installation (Nintendo 3DS with Luma3DS)

### Option A: Wireless Install via QR Code (FBI)
1. Ensure your 3DS is connected to Wi-Fi and open **FBI**.
2. Go to **Remote Install** > **Scan QR Code**.
3. Scan the QR code below (or from the **[Releases](../../releases/latest)** page) and confirm installation:

![FBI QR Code](../../releases/download/latest/qr.png)

### Option B: Manual Install via SD Card
1. Go to the **[Releases](../../releases/latest)** page and download **`FileExplorer3DS.cia`**.
2. Copy **`FileExplorer3DS.cia`** to your 3DS SD card (e.g. inside the `cias/` folder).
3. Open **FBI** on your 3DS, navigate to `SD` > `cias/`, select **`FileExplorer3DS.cia`**, and choose **Install and delete CIA**.

---

## 🛠️ Automated Cloud Build
Every commit automatically compiles the `.cia` file, custom folder + QR badge icon, 4-note HOME jingle, and QR code using **GitHub Actions**, **devkitARM**, **citro2d**, **quirc**, **bannertool**, and **makerom**.
