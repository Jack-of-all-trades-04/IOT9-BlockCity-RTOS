"""Generate engineering diagrams, plots, and EXIF-normalized photos for the Final Report.

Outputs into docs/figures/:
  - fig1_gantt_chart.png
  - fig2_hardware_schematic.png
  - fig3_software_flowchart.png
  - fig4_testing_results.png
  - photos/*.jpeg / *.png (EXIF-transposed & web/report-sized copies of project photos)
"""

from pathlib import Path
from PIL import Image, ImageOps
import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import matplotlib.patches as mpatches
from matplotlib.patches import FancyBboxPatch
import numpy as np

FIG_DIR = Path("docs/figures")
PHOTO_OUT_DIR = FIG_DIR / "photos"

PHOTO_SOURCES = [
    ("docs/Foto_Sisi_Atas.jpeg", "Foto_Sisi_Atas.jpeg"),
    ("docs/Foto_Sisi_Depan.jpeg", "Foto_Sisi_Depan.jpeg"),
    ("docs/Foto_Sisi_Belakang.jpeg", "Foto_Sisi_Belakang.jpeg"),
    ("docs/Foto_Sisi_Kanan.jpeg", "Foto_Sisi_Kanan.jpeg"),
    ("docs/Foto_Sisi_Kiri.jpeg", "Foto_Sisi_Kiri.jpeg"),
    ("raw_data/Buildings_Type_Overhead.jpeg", "Buildings_Type_Overhead.jpeg"),
    ("raw_data/Size_Each_Building_In_Grid.png", "Size_Each_Building_In_Grid.png"),
]


def normalize_photos() -> None:
    """Apply EXIF orientation and resize large photos cleanly for Word/Markdown embedding."""
    PHOTO_OUT_DIR.mkdir(parents=True, exist_ok=True)
    for src_str, dst_name in PHOTO_SOURCES:
        src = Path(src_str)
        if not src.exists():
            raise FileNotFoundError(f"Missing expected photo: {src}")
        dst = PHOTO_OUT_DIR / dst_name
        with Image.open(src) as img:
            fixed = ImageOps.exif_transpose(img)
            if fixed.width > 1400:
                ratio = 1400.0 / fixed.width
                fixed = fixed.resize(
                    (1400, max(1, int(round(fixed.height * ratio)))),
                    Image.Resampling.LANCZOS,
                )
            if dst.suffix.lower() in {".jpg", ".jpeg"}:
                if fixed.mode != "RGB":
                    fixed = fixed.convert("RGB")
                fixed.save(dst, format="JPEG", quality=88, optimize=True)
            else:
                fixed.save(dst, format="PNG", optimize=True)


def generate_fig1_gantt() -> None:
    """Create Fig 1: Project Timeline and Milestones Gantt Chart (Nov 23 - Dec 6, 2026)."""
    fig, ax = plt.subplots(figsize=(10.5, 4.4), dpi=220)
    fig.patch.set_facecolor("white")
    ax.set_facecolor("#F8FAFC")

    tasks = [
        ("d) Final Assembly, FOMO v3 Tuning,\nTesting & Report Submission", 11.0, 3.0, "#0F766E", "Dec 4 - Dec 6"),
        ("c) Firmware Integration (RTOS/Mesh/\nNimBLE), FOMO & Cloud Bridge", 8.0, 4.0, "#0284C7", "Dec 1 - Dec 4"),
        ("b) Software Development: Dataset (86+),\n7-Class Ruleset & Node-RED 3D Pivot", 4.0, 5.0, "#2563EB", "Nov 27 - Dec 1"),
        ("a) Hardware Design, Wiring Schematic,\n22x23 Rig & Sensor Calibration", 0.0, 4.0, "#1E3A8A", "Nov 23 - Nov 26"),
    ]

    for idx, (label, start, dur, color, date_txt) in enumerate(tasks):
        ax.barh(idx, dur, left=start, height=0.56, color=color, edgecolor="white", linewidth=1.2, zorder=3)
        place_left = (start + dur) > 10.5
        ax.text(
            start - 0.18 if place_left else start + dur + 0.18,
            idx,
            date_txt,
            va="center",
            ha="right" if place_left else "left",
            fontsize=8.5,
            fontweight="bold",
            color="#0F172A",
            bbox=dict(boxstyle="round,pad=0.2", facecolor="white", edgecolor="#CBD5E1", alpha=0.95),
            zorder=4,
        )

    # Submission deadline marker
    ax.axvline(13.8, color="#DC2626", linestyle="--", linewidth=1.5, zorder=4)
    ax.text(13.65, 3.5, "Submission Deadline\nDec 6, 23:59 WIB", color="#DC2626", fontsize=8, fontweight="bold", ha="right", va="top")

    ax.set_yticks(range(len(tasks)))
    ax.set_yticklabels([t[0] for t in tasks], fontsize=9, fontweight="bold", color="#1E293B")
    ax.set_xlim(0, 14.3)
    ax.set_ylim(-0.6, 3.7)

    day_ticks = [0, 2, 4, 6, 8, 10, 12, 14]
    day_labels = ["Nov 23", "Nov 25", "Nov 27", "Nov 29", "Dec 1", "Dec 3", "Dec 5", "Dec 7"]
    ax.set_xticks(day_ticks)
    ax.set_xticklabels(day_labels, fontsize=8.5, color="#334155")
    ax.grid(axis="x", linestyle=":", color="#CBD5E1", zorder=1)
    ax.spines["top"].set_visible(False)
    ax.spines["right"].set_visible(False)
    ax.set_title(
        "Project Timeline & Milestones (Nov 23 - Dec 6, 2026)",
        fontsize=11,
        fontweight="bold",
        color="#0F172A",
        pad=12,
    )
    ax.set_xlabel("Timeline (2026)", fontsize=9, fontweight="bold", color="#334155")
    plt.tight_layout()
    fig.savefig(FIG_DIR / "fig1_gantt_chart.png", dpi=220)
    plt.close(fig)


def _draw_box(ax, x, y, w, h, title, lines, fc="#EFF6FF", ec="#1D4ED8", tc="#1E3A8A", fs_title=9, fs_body=7.4):
    box = FancyBboxPatch(
        (x, y), w, h,
        boxstyle="round,pad=0.12,rounding_size=0.18",
        facecolor=fc, edgecolor=ec, linewidth=1.6, zorder=3
    )
    ax.add_patch(box)
    ax.text(x + w / 2, y + h - 0.24, title, ha="center", va="top", fontsize=fs_title, fontweight="bold", color=tc, zorder=4)
    if lines:
        body = "\n".join(lines)
        ax.text(x + w / 2, y + h - 0.56, body, ha="center", va="top", fontsize=fs_body, color="#0F172A", linespacing=1.32, zorder=4)


def _arrow(ax, x1, y1, x2, y2, label="", color="#334155", rad=0.0, lx_off=0.0, ly_off=0.0):
    ax.annotate(
        "",
        xy=(x2, y2), xytext=(x1, y1),
        arrowprops=dict(
            arrowstyle="-|>", color=color, lw=1.5,
            connectionstyle=f"arc3,rad={rad}", shrinkA=4, shrinkB=4
        ),
        zorder=5
    )
    if label:
        mx = (x1 + x2) / 2 + lx_off
        my = (y1 + y2) / 2 + ly_off
        ax.text(
            mx, my, label, ha="center", va="center", fontsize=7.0, fontweight="bold", color=color,
            bbox=dict(boxstyle="round,pad=0.18", facecolor="white", edgecolor=color, alpha=0.95),
            zorder=6
        )


def generate_fig2_schematic() -> None:
    """Create Fig 2: System Hardware Architecture & Pinout Wiring Schematic."""
    fig, ax = plt.subplots(figsize=(11.5, 6.4), dpi=220)
    fig.patch.set_facecolor("white")
    ax.set_xlim(0, 14)
    ax.set_ylim(0, 8.2)
    ax.axis("off")

    ax.text(
        7.0, 7.92,
        "BlockCity RTOS — Hardware Architecture, Symmetric Sensor Pinout & Network Links",
        ha="center", va="center", fontsize=12, fontweight="bold", color="#0F172A"
    )

    # Power Rail / Supply
    _draw_box(
        ax, 0.3, 6.25, 3.6, 1.3,
        "Power Distribution (MB102 + USB)",
        [
            "• 5V Rail -> MQ-02 Heaters (Land A & B)",
            "• 3.3V Rail -> DHT11 VCC + Pull-Ups",
            "• Shared GND across MCU & Divider",
            "• Dedicated USB 5V/2A -> ESP32-CAM-MB",
        ],
        fc="#FEF3C7", ec="#D97706", tc="#92400E"
    )

    # Land A Sensors
    _draw_box(
        ax, 0.3, 3.45, 3.6, 2.35,
        "Land A Sensors (Rows 0..11)",
        [
            "DHT11 Temp & Humidity:",
            "  DATA -> GPIO21 | VCC 3.3V | GND",
            "MQ-02 Gas / Smoke Sensor:",
            "  VCC 5V | AO -> 1kOhm/2kOhm Divider",
            "  -> GPIO34 (ADC1_CH6, <= 3.33V)",
            "External Sun LEDs (GPIO25/26): OFF",
            "  (Postponed; firmware driven LOW)",
        ],
        fc="#ECFDF5", ec="#059669", tc="#065F46"
    )

    # Land B Sensors
    _draw_box(
        ax, 0.3, 0.45, 3.6, 2.55,
        "Land B Sensors (Rows 12..22)",
        [
            "Symmetric Sensor Pinout:",
            "• DHT11 DATA -> GPIO21 (3.3V)",
            "• MQ-02 AO -> 1k/2k Divider -> GPIO34",
            "• Wake Button -> GPIO33 (INPUT_PULLUP)",
            "• Status LED -> GPIO2 (Blink/Solid ON)",
            "• External LEDs GPIO25/26 -> OUTPUT LOW",
        ],
        fc="#ECFDF5", ec="#059669", tc="#065F46"
    )

    # ESP32-1 Master
    _draw_box(
        ax, 4.75, 3.45, 4.2, 2.55,
        "ESP32-1 (Land A Master | COM7)",
        [
            "NodeMCU-32S | Dual-Core FreeRTOS SMP",
            "• Core 0: Mesh Root (:5555), HTTP :8080,",
            "  Supabase HTTPS (radioHeapMutex)",
            "• Core 1: CityEngine, SensorA, NimBLE Scan",
            "• NVS Flash Persistence (Preferences.h)",
            "• Local API: http://192.168.137.116:8080",
        ],
        fc="#EFF6FF", ec="#1D4ED8", tc="#1E3A8A"
    )

    # ESP32-2 Expansion
    _draw_box(
        ax, 4.75, 0.45, 4.2, 2.55,
        "ESP32-2 (Land B Expansion | COM3)",
        [
            "NodeMCU-32S | AlteriomPainlessMesh Leaf",
            "• Boots LOCKED in CPU 80 MHz Standby",
            "  (WIFI_PS_NONE; auto-detect Ch 0->1)",
            "• Unlocks on Rp 1,500 UNLOCK_BLOCK_B",
            "• Scales CPU -> 240 MHz & Streams B-Land",
            "  DHT11 + MQ-02 Telemetry every 3 s",
        ],
        fc="#EFF6FF", ec="#0284C7", tc="#0C4A6E"
    )

    # ESP32-CAM Overhead
    _draw_box(
        ax, 4.75, 6.25, 4.2, 1.35,
        "ESP32-CAM (AI Thinker OV2640 | COM9)",
        [
            "• Overhead ~40 cm over 22x23 LEGO Grid",
            "• XCLK 10 MHz | Flash LED GPIO4 (Duty 25)",
            "• 7-Class 160x160 int8 FOMO + 2-Frame Filter",
        ],
        fc="#F3E8FF", ec="#7C3AED", tc="#5B21B6"
    )

    # Node-RED 3D Twin & Dashboard
    _draw_box(
        ax, 9.8, 3.85, 3.9, 3.5,
        "Node-RED Platform (:1880)",
        [
            "• /blockcity: Three.js 3D LEGO City Twin",
            "  (22x23 grid, 7 models, 24h sky lighting)",
            "• /dashboard: Dashboard 2.0 Live Charts",
            "  (Money, Pop, Climate, Pollution Gauges)",
            "• Poll 0.6s GET /api/state",
            "• Commands: POST /api/command",
            "  (Buy, Sell, Unlock B, Speed, Event)",
        ],
        fc="#FFF1F2", ec="#E11D48", tc="#9F1239"
    )

    # Supabase & BLE
    _draw_box(
        ax, 9.8, 1.65, 3.9, 1.8,
        "Supabase PostgreSQL (Cloud)",
        [
            "• PostgREST /rest/v1/city_telemetry",
            "• PostgREST /rest/v1/building_events",
            "• Auth: apikey (sb_publishable_*) + GRANT",
        ],
        fc="#F0FDFA", ec="#0D9488", tc="#115E59"
    )
    _draw_box(
        ax, 9.8, 0.35, 3.9, 1.0,
        "BLE Mayor Proximity (NimBLE)",
        [
            "Scans 'MayorPhone' RSSI > -75 dBm -> +10% Tax",
        ],
        fc="#F1F5F9", ec="#475569", tc="#1E293B"
    )

    # Wiring & Network Arrows
    _arrow(ax, 3.9, 4.6, 4.75, 4.6, "GPIO21/34", "#059669")
    _arrow(ax, 3.9, 1.7, 4.75, 1.7, "GPIO21/34/33", "#059669")
    _arrow(ax, 2.1, 6.25, 2.1, 5.8, "5V / 3.3V", "#D97706", lx_off=0.6)
    _arrow(ax, 6.85, 6.25, 6.85, 6.0, "POST /api/vision", "#7C3AED", lx_off=1.0)
    _arrow(ax, 6.45, 3.45, 6.45, 3.0, "ESP-MESH (BlockCityMesh:5555)", "#0284C7", lx_off=-0.2)
    _arrow(ax, 6.8, 3.0, 6.8, 3.45, "", "#0284C7")
    _arrow(ax, 8.95, 5.2, 9.8, 5.45, "HTTP :8080\nCORS Poll/Cmd", "#E11D48", ly_off=0.52)
    _arrow(ax, 9.8, 4.7, 8.95, 4.45, "", "#E11D48")
    _arrow(ax, 8.95, 3.8, 9.8, 2.55, "HTTPS\nPostgREST", "#0D9488", lx_off=0.22, ly_off=0.18)
    _arrow(ax, 8.95, 3.45, 9.8, 0.85, "NimBLE Scan", "#475569", lx_off=0.0, ly_off=-0.45)

    plt.tight_layout()
    fig.savefig(FIG_DIR / "fig2_hardware_schematic.png", dpi=220)
    plt.close(fig)


def generate_fig3_flowchart() -> None:
    """Create Fig 3: FreeRTOS Dual-Core SMP Architecture & End-to-End Game Flowchart."""
    fig, ax = plt.subplots(figsize=(11.5, 6.6), dpi=220)
    fig.patch.set_facecolor("white")
    ax.set_xlim(0, 14)
    ax.set_ylim(0, 8.6)
    ax.axis("off")

    ax.text(
        7.0, 8.32,
        "BlockCity RTOS — FreeRTOS SMP Task Partitioning & Physical-Digital Twin Flowchart",
        ha="center", va="center", fontsize=12, fontweight="bold", color="#0F172A"
    )

    # Left panel container: FreeRTOS SMP on ESP32-1
    smp_bg = FancyBboxPatch((0.25, 0.35), 6.5, 7.6, boxstyle="round,pad=0.12", facecolor="#F8FAFC", edgecolor="#94A3B8", lw=1.4, zorder=1)
    ax.add_patch(smp_bg)
    ax.text(3.5, 7.72, "ESP32-1 (block_a) FreeRTOS Dual-Core SMP Architecture", ha="center", va="center", fontsize=10, fontweight="bold", color="#1E3A8A")

    _draw_box(ax, 0.45, 6.45, 2.9, 1.0, "Core 0: Network & Cloud", [
        "• NetMesh (Prio 3): Mesh Root",
        "• HttpApi (Prio 3): :8080 REST",
        "• Supabase (Prio 1): HTTPS",
    ], fc="#EFF6FF", ec="#1D4ED8", tc="#1E3A8A", fs_title=8.5, fs_body=7.2)

    _draw_box(ax, 3.65, 6.45, 2.9, 1.0, "Core 1: Control & Sensing", [
        "• CityEngine (Prio 2): Rules/NVS",
        "• SensorA (Prio 2): DHT11+MQ02",
        "• BleMayor (Prio 1): NimBLE Scan",
    ], fc="#ECFDF5", ec="#059669", tc="#065F46", fs_title=8.5, fs_body=7.2)

    _draw_box(ax, 0.45, 4.75, 6.1, 1.25, "Synchronization Primitives & Boot Safety (PR #1)", [
        "• netStackReady gate: Delays HttpApi & NimBLE until lwIP core lock initializes",
        "• radioHeapMutex (3s timeout): Serializes NimBLE init/deinit & TLS (~40 KB heap)",
        "• cityMutex (200ms timeout): Guards CityState & NVS Preferences persistence",
    ], fc="#FEF3C7", ec="#D97706", tc="#92400E", fs_title=8.6, fs_body=7.3)

    _draw_box(ax, 0.45, 3.15, 6.1, 1.15, "4 Decoupled FreeRTOS Queues", [
        "visionQueue (4)  <- OV2640 POST /api/vision JSON boxes",
        "meshRxQueue (8) / meshTxQueue (8) <-> ESP32-2 Land B Mesh",
        "supabaseQueue (4) -> Background PostgREST Batch Insert",
    ], fc="#F3E8FF", ec="#7C3AED", tc="#5B21B6", fs_title=8.6, fs_body=7.3)

    _draw_box(ax, 0.45, 1.7, 6.1, 1.0, "Dynamic Software Timer (Module 5: xTimerCreate)", [
        "HourTick Period: 1x = 60,000 ms  |  6x = 10,000 ms  |  12x = 5,000 ms",
        "Triggers hourTickSemaphore -> CityEngine computes 24h/30d tick & events",
    ], fc="#E0F2FE", ec="#0284C7", tc="#0C4A6E", fs_title=8.6, fs_body=7.3)

    _draw_box(ax, 0.45, 0.55, 6.1, 0.85, "ESP32-2 (block_b) Power Mgmt (Module 8)", [
        "Locked: CPU 80 MHz standby | Unlocked (Rp 1,500): CPU 240 MHz + 3s Telemetry",
    ], fc="#F1F5F9", ec="#475569", tc="#1E293B", fs_title=8.3, fs_body=7.1)

    _arrow(ax, 1.9, 6.45, 1.9, 6.0, "", "#1D4ED8")
    _arrow(ax, 5.1, 6.45, 5.1, 6.0, "", "#059669")
    _arrow(ax, 3.5, 4.75, 3.5, 4.3, "", "#7C3AED")
    _arrow(ax, 3.5, 3.15, 3.5, 2.7, "", "#0284C7")
    _arrow(ax, 3.5, 1.7, 3.5, 1.4, "", "#475569")

    # Right panel container: Physical-Digital Twin Game Loop
    flow_bg = FancyBboxPatch((7.15, 0.35), 6.6, 7.6, boxstyle="round,pad=0.12", facecolor="#F8FAFC", edgecolor="#94A3B8", lw=1.4, zorder=1)
    ax.add_patch(flow_bg)
    ax.text(10.45, 7.72, "End-to-End Physical-Digital Twin Operational Loop", ha="center", va="center", fontsize=10, fontweight="bold", color="#9F1239")

    steps = [
        ("1. Web Permit Purchase (/blockcity)", ["Player clicks Build (7 classes) or Unlock Land B (Rp 1,500)", "ESP32-1 checks Money & Pop rules (e.g. Pabrik 10 Pop, Statue 50)"], "#FFF1F2", "#E11D48", "#9F1239"),
        ("2. Physical LEGO Placement (22x23 Grid)", ["Player places LEGO structure on Land A (0..11) or Land B (12..22)", "Or skips permit -> tested as unauthorized / ILLEGAL build"], "#ECFDF5", "#059669", "#065F46"),
        ("3. ESP32-CAM FOMO Inference (200 ms Loop)", ["OV2640 240x240 JPEG -> PSRAM 160x160 RGB888 -> int8 FOMO", "board_mapper.h + TwoFrameFilter -> POST /api/vision JSON"], "#F3E8FF", "#7C3AED", "#5B21B6"),
        ("4. CityEngine Reconcile & Sensor Fusion", ["Matches permit queue vs physical bricks; 3-frame remove -> +50% refund", "Fuses Land A & Land B DHT11 (Climate) + MQ-02 (Air) + NimBLE Boost"], "#EFF6FF", "#1D4ED8", "#1E3A8A"),
        ("5. Hourly/Monthly Tick & Twin Sync", ["Applies Blackout (-50%), Anarchy (<30%), Climate PLTN -40%, Events", "Updates Node-RED 3D (/blockcity, 0.6s) & Supabase PostgreSQL"], "#F0FDFA", "#0D9488", "#115E59"),
    ]

    y_top = 6.32
    for idx, (st_title, st_lines, fc, ec, tc) in enumerate(steps):
        _draw_box(ax, 7.45, y_top, 6.0, 1.05, st_title, st_lines, fc=fc, ec=ec, tc=tc, fs_title=8.6, fs_body=7.2)
        if idx < len(steps) - 1:
            _arrow(ax, 10.45, y_top, 10.45, y_top - 0.37, "", ec)
        y_top -= 1.42

    plt.tight_layout()
    fig.savefig(FIG_DIR / "fig3_software_flowchart.png", dpi=220)
    plt.close(fig)


def generate_fig4_results() -> None:
    """Create Fig 4: FOMO int8 Progression (v1->v3) & Firmware Memory Footprint."""
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(11.5, 4.8), dpi=220)
    fig.patch.set_facecolor("white")

    # Panel A: FOMO v1 -> v2 -> v3 progression + per-class v3 F1
    classes = ["Overall\nNon-BG F1", "Overall\nMacro F1", "Overall\nRecall"]
    v1_vals = [0.779, 0.793, 0.815]
    v2_vals = [0.836, 0.860, 0.849]
    v3_vals = [0.864, 0.879, 0.937]

    x = np.arange(len(classes))
    w = 0.24
    ax1.set_facecolor("#F8FAFC")
    b1 = ax1.bar(x - w, v1_vals, width=w, label="v1 (160x160, Initial)", color="#94A3B8", edgecolor="white")
    b2 = ax1.bar(x, v2_vals, width=w, label="v2 (96x96, 84/20 split)", color="#38BDF8", edgecolor="white")
    b3 = ax1.bar(x + w, v3_vals, width=w, label="v3 (160x160, 84/20 - Winner)", color="#0F766E", edgecolor="white")

    for bars in (b1, b2, b3):
        for bar in bars:
            h = bar.get_height()
            ax1.text(bar.get_x() + bar.get_width() / 2, h + 0.014, f"{h:.3f}", ha="center", va="bottom", fontsize=7.5, fontweight="bold", color="#0F172A")

    ax1.set_xticks(x)
    ax1.set_xticklabels(classes, fontsize=8.8, fontweight="bold", color="#1E293B")
    ax1.set_ylim(0, 1.24)
    ax1.set_ylabel("Validation Score (int8)", fontsize=8.8, fontweight="bold", color="#334155")
    ax1.set_title("(a) Edge Impulse FOMO int8 Progression (0 Cross-Class Errors)", fontsize=9.8, fontweight="bold", color="#0F172A", pad=8)
    ax1.legend(loc="upper left", fontsize=7.6, framealpha=0.95)
    ax1.grid(axis="y", linestyle=":", color="#CBD5E1")
    ax1.spines["top"].set_visible(False)
    ax1.spines["right"].set_visible(False)

    # Panel B: Firmware Memory Footprint (%)
    envs = ["block_a\n(Pre-PR#1\nBluedroid)", "block_a\n(PR#1\nNimBLE)", "block_b\n(Mesh Leaf)", "esp32_cam\n(FOMO v1-4)"]
    ram_pct = [20.9, 19.6, 16.0, 21.2]
    flash_pct = [80.8, 68.6, 51.8, 46.6]

    x2 = np.arange(len(envs))
    w2 = 0.34
    ax2.set_facecolor("#F8FAFC")
    r_bars = ax2.bar(x2 - w2 / 2, ram_pct, width=w2, label="DRAM Usage (% of 320 KB)", color="#2563EB", edgecolor="white")
    f_bars = ax2.bar(x2 + w2 / 2, flash_pct, width=w2, label="Flash Usage (% of 3.0 MB App)", color="#F59E0B", edgecolor="white")

    for bars in (r_bars, f_bars):
        for bar in bars:
            h = bar.get_height()
            ax2.text(bar.get_x() + bar.get_width() / 2, h + 1.4, f"{h:.1f}%", ha="center", va="bottom", fontsize=7.6, fontweight="bold", color="#0F172A")

    ax2.set_xticks(x2)
    ax2.set_xticklabels(envs, fontsize=8.2, fontweight="bold", color="#1E293B")
    ax2.set_ylim(0, 98)
    ax2.set_ylabel("Resource Utilization (%)", fontsize=8.8, fontweight="bold", color="#334155")
    ax2.set_title("(b) PlatformIO Compiled Memory Footprint (huge_app.csv)", fontsize=9.8, fontweight="bold", color="#0F172A", pad=8)
    ax2.legend(loc="upper right", fontsize=7.8, framealpha=0.95)
    ax2.grid(axis="y", linestyle=":", color="#CBD5E1")
    ax2.spines["top"].set_visible(False)
    ax2.spines["right"].set_visible(False)

    plt.tight_layout()
    fig.savefig(FIG_DIR / "fig4_testing_results.png", dpi=220)
    plt.close(fig)


def main() -> None:
    FIG_DIR.mkdir(parents=True, exist_ok=True)
    normalize_photos()
    generate_fig1_gantt()
    generate_fig2_schematic()
    generate_fig3_flowchart()
    generate_fig4_results()
    print("Generated all figures and normalized photos in", FIG_DIR)


if __name__ == "__main__":
    main()
