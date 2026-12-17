"""Generate presentation charts, 3D city preview, and vision sample into docs/figures/pptx/."""

import json
import shutil
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
from mpl_toolkits.mplot3d.art3d import Poly3DCollection

OUT_DIR = Path("docs/figures/pptx")
V3_JSON = Path(
    "raw_data/batch_2/v3-ei-novanest-project-1-object-detection-model-evaluation-metrics-json-file-model.3 (1).json"
)
CAM_SAMPLE_SRC = Path("raw_data/batch_2/capture (15).jpg")


def generate_per_class_fomo_v3() -> None:
    """Plot per-class Precision, Recall, and F1 from the verified v3 FOMO int8 validation JSON."""
    with V3_JSON.open("r", encoding="utf-8") as f:
        data = json.load(f)

    m = data["validation"]["int8"]
    class_names = m["class_names"]
    cr = m["classification_report"]
    non_bg = m["non_background"]
    macro_f1 = cr["macro avg"]["f1-score"]

    items = []
    for idx, name in enumerate(class_names):
        if idx == 0 or name == "_background":
            continue
        rep = cr[str(idx)]
        items.append(
            (
                name.replace("_", "\n"),
                float(rep["precision"]),
                float(rep["recall"]),
                float(rep["f1-score"]),
                int(rep["support"]),
            )
        )
    # Sort descending by F1 score for clear visual storytelling
    items.sort(key=lambda t: t[3], reverse=True)

    labels = [t[0] for t in items]
    prec = [t[1] for t in items]
    rec = [t[2] for t in items]
    f1s = [t[3] for t in items]

    fig, ax = plt.subplots(figsize=(9.2, 4.7), dpi=220)
    fig.patch.set_facecolor("white")
    ax.set_facecolor("#F8FAFC")

    x = np.arange(len(labels))
    w = 0.25
    b1 = ax.bar(x - w, prec, width=w, label="Precision", color="#38BDF8", edgecolor="white")
    b2 = ax.bar(x, rec, width=w, label="Recall (90%-100%)", color="#0EA5E9", edgecolor="white")
    b3 = ax.bar(x + w, f1s, width=w, label="F1 Score", color="#0F766E", edgecolor="white")

    for bar in b3:
        h = bar.get_height()
        ax.text(
            bar.get_x() + bar.get_width() / 2,
            h + 0.015,
            f"{h:.2f}",
            ha="center",
            va="bottom",
            fontsize=8.0,
            fontweight="bold",
            color="#0F172A",
        )

    ax.axhline(0.90, color="#16A34A", linestyle="--", linewidth=1.1, alpha=0.7)
    ax.text(len(labels) - 0.52, 0.915, "90% Target", color="#15803D", fontsize=7.8, fontweight="bold", ha="right")

    ax.set_xticks(x)
    ax.set_xticklabels(labels, fontsize=8.8, fontweight="bold", color="#1E293B")
    ax.set_ylim(0, 1.26)
    ax.set_ylabel("Score (int8 Validation)", fontsize=9.0, fontweight="bold", color="#334155")
    ax.set_title(
        f"FOMO v3 (160x160 int8): Macro F1 = {macro_f1:.3f} | "
        f"Non-BG F1 = {non_bg['f1']:.3f} | Recall = {non_bg['recall']*100:.1f}%",
        fontsize=9.8,
        fontweight="bold",
        color="#0F172A",
        pad=10,
    )
    ax.legend(loc="upper center", ncol=3, fontsize=8.2, framealpha=0.95)
    ax.grid(axis="y", linestyle=":", color="#CBD5E1")
    ax.spines["top"].set_visible(False)
    ax.spines["right"].set_visible(False)
    plt.tight_layout()
    fig.savefig(OUT_DIR / "per_class_fomo_v3.png", dpi=220)
    plt.close(fig)


def generate_hybrid_cooling_chart() -> None:
    """Plot Real + Virtual averaged temperature effect per land and PR #1 Flash/RAM savings."""
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(9.6, 4.3), dpi=220)
    fig.patch.set_facecolor("white")

    # Panel 1: Real (30.0 C) vs Virtual vs Averaged (Real+Virtual)/2 across land scenarios
    scenarios = ["Empty\nLand", "+1 Pabrik\n(+6C V)", "+1 Sungai\n(-4C V)", "+1 Hutan\n(-5C V)", "+Sungai\n& Hutan"]
    real_t = [30.0, 30.0, 30.0, 30.0, 30.0]
    virt_t = [30.0, 36.0, 26.0, 25.0, 21.0]
    avg_t = [0.5 * (r + v) for r, v in zip(real_t, virt_t)]

    x = np.arange(len(scenarios))
    w = 0.26
    ax1.set_facecolor("#F8FAFC")
    ax1.bar(x - w, real_t, width=w, label="Real DHT11", color="#94A3B8", edgecolor="white")
    ax1.bar(x, virt_t, width=w, label="Virtual Offset", color="#F59E0B", edgecolor="white")
    ba = ax1.bar(x + w, avg_t, width=w, label="Fused Avg (R+V)/2", color="#0284C7", edgecolor="white")
    for bar in ba:
        h = bar.get_height()
        ax1.text(bar.get_x() + bar.get_width() / 2, h + 0.5, f"{h:.1f}°", ha="center", va="bottom", fontsize=7.6, fontweight="bold", color="#0F172A")

    ax1.set_xticks(x)
    ax1.set_xticklabels(scenarios, fontsize=8.0, fontweight="bold", color="#1E293B")
    ax1.set_ylim(0, 47)
    ax1.set_ylabel("Temperature (°C)", fontsize=8.8, fontweight="bold", color="#334155")
    ax1.set_title("(a) Real + Virtual Thermal Cooling Effect", fontsize=9.5, fontweight="bold", color="#0F172A", pad=8)
    ax1.legend(loc="upper right", ncol=2, fontsize=7.4, framealpha=0.95)
    ax1.grid(axis="y", linestyle=":", color="#CBD5E1")
    ax1.spines["top"].set_visible(False)
    ax1.spines["right"].set_visible(False)

    # Panel 2: Building Hourly Effects (Pollution vs Happiness / Money impact summary)
    bldgs = ["Rumah", "PLTN", "Sungai", "Hutan", "Pabrik", "Gedung", "Patung"]
    costs_k = [0.2, 0.3, 0.1, 0.1, 0.3, 1.0, 5.0]
    hap_d = [0, 0, 3, 1, 0, 0, 20]
    pol_d = [0, 0, -2, -4, 5, 0, 0]

    x2 = np.arange(len(bldgs))
    w2 = 0.28
    ax2.set_facecolor("#F8FAFC")
    ax2.bar(x2 - w2, hap_d, width=w2, label="Happiness / hr", color="#22C55E", edgecolor="white")
    ax2.bar(x2, pol_d, width=w2, label="Pollution / hr", color="#EF4444", edgecolor="white")
    ax2.bar(x2 + w2, costs_k, width=w2, label="Permit (k Rp)", color="#6366F1", edgecolor="white")
    ax2.axhline(0, color="#475569", linewidth=0.8)
    ax2.set_xticks(x2)
    ax2.set_xticklabels(bldgs, fontsize=8.0, fontweight="bold", color="#1E293B")
    ax2.set_ylim(-6, 23)
    ax2.set_ylabel("Hourly Delta / Cost (k Rp)", fontsize=8.8, fontweight="bold", color="#334155")
    ax2.set_title("(b) 7-Class Urban Balance Matrix", fontsize=9.5, fontweight="bold", color="#0F172A", pad=8)
    ax2.legend(loc="upper left", fontsize=7.4, framealpha=0.95)
    ax2.grid(axis="y", linestyle=":", color="#CBD5E1")
    ax2.spines["top"].set_visible(False)
    ax2.spines["right"].set_visible(False)

    plt.tight_layout()
    fig.savefig(OUT_DIR / "hybrid_cooling_chart.png", dpi=220)
    plt.close(fig)


def _draw_prism(ax, x, y, z, dx, dy, dz, color, alpha=0.92, edge="#0F172A"):
    """Draw a 3D rectangular prism for the 22x23 isometric LEGO city render."""
    verts = [
        [(x, y, z), (x + dx, y, z), (x + dx, y + dy, z), (x, y + dy, z)],
        [(x, y, z + dz), (x + dx, y, z + dz), (x + dx, y + dy, z + dz), (x, y + dy, z + dz)],
        [(x, y, z), (x + dx, y, z), (x + dx, y, z + dz), (x, y, z + dz)],
        [(x, y + dy, z), (x + dx, y + dy, z), (x + dx, y + dy, z + dz), (x, y + dy, z + dz)],
        [(x, y, z), (x, y + dy, z), (x, y + dy, z + dz), (x, y, z + dz)],
        [(x + dx, y, z), (x + dx, y + dy, z), (x + dx, y + dy, z + dz), (x + dx, y, z + dz)],
    ]
    poly = Poly3DCollection(verts, facecolors=color, linewidths=0.6, edgecolors=edge, alpha=alpha)
    ax.add_collection3d(poly)


def generate_city3d_preview() -> None:
    """Render an isometric 22x23 BlockCity 3D Twin preview matching nodered/city3d.html."""
    fig = plt.figure(figsize=(7.6, 5.0), dpi=220)
    ax = fig.add_subplot(111, projection="3d")
    fig.patch.set_facecolor("#0F172A")
    ax.set_facecolor("#0F172A")

    # Land A (rows 0..11, green) & Land B (rows 12..22, unlocked gold)
    _draw_prism(ax, 0, 0, -0.6, 22, 12, 0.6, "#16A34A", alpha=0.85)
    _draw_prism(ax, 0, 12, -0.6, 22, 11, 0.6, "#CA8A04", alpha=0.85)

    # Sample placed buildings across both lands matching city_logic specs
    # Rumah (2x2)
    _draw_prism(ax, 3, 2, 0, 2, 2, 1.5, "#16A34A")
    _draw_prism(ax, 3.2, 2.2, 1.5, 1.6, 1.6, 0.9, "#EAB308")
    # PLTN (2x2)
    _draw_prism(ax, 15, 2, 0, 2, 2, 2.4, "#1D4ED8")
    _draw_prism(ax, 15.4, 2.4, 2.4, 1.2, 1.2, 1.1, "#38BDF8")
    # Sungai (4x2)
    _draw_prism(ax, 6, 6, 0, 4, 2, 0.45, "#06B6D4")
    # Hutan (2x1)
    _draw_prism(ax, 11, 8, 0, 2, 1, 1.3, "#65A30D")
    _draw_prism(ax, 12, 4, 0, 2, 1, 1.3, "#65A30D")
    # Pabrik (4x2)
    _draw_prism(ax, 2, 14, 0, 4, 2, 2.0, "#94A3B8")
    _draw_prism(ax, 4.8, 14.3, 2.0, 0.9, 1.2, 1.4, "#EF4444")
    # Gedung (4x2)
    _draw_prism(ax, 13, 14, 0, 4, 2, 3.8, "#0EA5E9")
    _draw_prism(ax, 13.4, 14.3, 3.8, 3.2, 1.4, 1.4, "#DC2626")
    # Patung Merdeka (8x2) on Land B
    _draw_prism(ax, 7, 18, 0, 8, 2, 1.2, "#38BDF8")
    _draw_prism(ax, 9, 18.3, 1.2, 4, 1.4, 2.2, "#22C55E")
    _draw_prism(ax, 10.2, 18.5, 3.4, 1.6, 1.0, 1.4, "#FACC15")

    ax.set_xlim(0, 22)
    ax.set_ylim(0, 23)
    ax.set_zlim(-0.8, 6.0)
    ax.view_init(elev=28, azim=-48)
    ax.set_axis_off()
    ax.set_title(
        "Three.js 3D Web Twin Architecture (/blockcity) — 22x23 Dual-Zone Grid",
        color="#F8FAFC",
        fontsize=10.5,
        fontweight="bold",
        pad=4,
    )
    plt.tight_layout()
    fig.savefig(OUT_DIR / "city3d_preview.png", dpi=220, facecolor="#0F172A")
    plt.close(fig)


def main() -> None:
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    generate_per_class_fomo_v3()
    generate_hybrid_cooling_chart()
    generate_city3d_preview()
    if CAM_SAMPLE_SRC.exists():
        shutil.copy2(CAM_SAMPLE_SRC, OUT_DIR / "cam_sample_7class.jpg")
    print("Generated PPTX visual assets in", OUT_DIR)


if __name__ == "__main__":
    main()
