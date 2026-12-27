# Waveshare ESP32-S3-Touch-AMOLED-2.06 — Physical Display Safe Zone Spec

> **Verified on physical hardware** (Waveshare 2.06" CO5300 AMOLED `410 × 502` running `MYWATCH.BIN` via Omni OS).
> This spec defines the exact **usable area** and **corner blind spots** caused by the physical curved glass bezel so no text, icon, or button is ever clipped.

---

## 1. Physical Screen Geometry

| Property | Value | Notes |
|---|---|---|
| **Logical Resolution** | `410 × 502 px` | Portrait (`x: 0..409`, `y: 0..501`) |
| **QSPI Column Offset** | `22 px` (`LCD_COL_OFFSET`) | Handled by display driver / BSP |
| **Physical Corner Radius** | **`R ≈ 78 px`** | Much larger than standard ~40–52px UI mockups |
| **Corner Blind Spots** | **4 corners** (`78 × 78 px` quarter-circle arc cutouts) | Pixels outside the `R=78` arc are physically hidden behind the black bezel |

---

## 2. Visual Zone Map (`410 × 502`)

```text
          x=0    x=58                        x=352   x=409
      y=0 +-------+----------------------------+-------+
          | BLIND |  <-- Top Safe Bar (294px)  | BLIND |
     y=22 | ARC   | [Back / Time]      [Batt%] | ARC   |
          | R=78  |                            | R=78  |
     y=64 +-------+----------------------------+-------+
          |  26   |                            |  26   |
          |  px   |                            |  px   |
          |       |      MAIN BODY SAFE AREA   |       |
          |       |       358 × 374 px         |       |
          |       |    (x: 26..384, y: 64..438)|       |
          |       |                            |       |
    y=438 +-------+----------------------------+-------+
          | BLIND |  <-- Bottom Safe Bar       | BLIND |
    y=474 | ARC   | [Footer / Dots / Pill Btn] | ARC   |
          | R=78  |                            | R=78  |
    y=501 +-------+----------------------------+-------+
```

---

## 3. Exact Placement Rules (Mandatory for `core_ui/` & HTML Mockups)

### A) Top Status / Header Zone (`y = 0 .. 64`)
* **Top Padding:** `>= 22 px` (`y >= 22`)
* **Left / Right Inset:** **`>= 58 px`** (`x: 58 .. 352`, usable width = **`294 px`**)
* **Rule:** Never place left-aligned or right-aligned text at `x < 58` or `x > 352` in this band (at `x = 26`, letters like `S`, `C`, `1`, `✕`, `%` are physically cut off by the bezel).
* **Keep corner labels short:** e.g., `✕ Back`, `‹ Apps`, `Control`, `SAT 26`, `86%`. Put extra info (like `3.98V`) in the center or body.

### B) Main Body Zone (`y = 64 .. 438`, height `374 px`)
* **Left / Right Inset:** **`>= 26 px`** (`x: 26 .. 384`, usable width = **`358 px`**)
* **Rule:** Fully clear of all 4 corner curves. Ideal for cards, lists, rings, charts, 9-icon Honeycomb grid, and 4×4 keypads.

### C) Bottom Footer / Action Zone (`y = 438 .. 501`)
* **Bottom Padding:** **`>= 24–28 px`** (`y <= 474`)
* **Corner Text (Left/Right aligned):** **`>= 58 px`** Left/Right inset (`x: 58 .. 352`)
* **Full-width Bottom Pill Buttons (e.g., `Open Apps`, `Stop AP`):**
  * Left/Right inset **`>= 48 px`** (`width <= 314 px`)
  * Bottom margin **`>= 28 px`**
  * Border radius **`>= 26 px`** (hugs the curved bezel harmoniously)
* **Bottom Row of Grid Buttons (e.g., Calculator bottom row):**
  * Bottom padding **`>= 32 px`**, Left/Right padding **`>= 28 px`**

### D) Corner Blind Spot Formula (For Automated Audits / `ui_audit.py`)
Any pixel `(x, y)` is **physically invisible (blind)** if it falls outside the `R = 78` rounded rectangle:
* Top-Left corner (`x < 78 && y < 78`): blind if `(78 - x)² + (78 - y)² > 78²`
* Top-Right corner (`x > 332 && y < 78`): blind if `(x - 332)² + (78 - y)² > 78²`
* Bottom-Left corner (`x < 78 && y > 424`): blind if `(78 - x)² + (y - 424)² > 78²`
* Bottom-Right corner (`x > 332 && y > 424`): blind if `(x - 332)² + (y - 424)² > 78²`

---

## 4. Recommended C Constants (`core_ui/` LVGL v9)

```c
#define WATCH_DISP_W            410
#define WATCH_DISP_H            502
#define WATCH_CORNER_RADIUS     78   /* Physical glass bezel corner radius */

/* Safe Insets */
#define WATCH_SAFE_TOP          22
#define WATCH_SAFE_BOTTOM       28
#define WATCH_SAFE_CORNER_X     58   /* Use in top/bottom 64px bands */
#define WATCH_SAFE_BODY_X       26   /* Use in middle body (y: 64..438) */
#define WATCH_SAFE_BTN_X        48   /* Use for bottom pill buttons */
#define WATCH_HEADER_H          62
```

---

## 5. Hardware Verification Log
* **Before Fix (`26px` L/R in header/footer):** Clipped on real watch — `✕` in `01B_PWR`, `S` & `%` in `02A_ANLG`, `C` in `02D_CTRL`, `1`, `%`, `Wa`, `de` in `03A_GRID`.
* **After Fix (`58px` L/R in header/footer, `22–28px` T/B, `48px` bottom pill):** All 4 sample screens verified clean and unclipped on physical Waveshare 2.06" AMOLED.
