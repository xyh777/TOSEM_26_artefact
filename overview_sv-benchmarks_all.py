import matplotlib.pyplot as plt
import numpy as np
import matplotlib.patches as mpatches
from matplotlib.lines import Line2D
from matplotlib.font_manager import FontProperties


series_names = [
    "Ignore-Default", "Ignore-Targeted", "Require-Default",
    "Require-Targeted", "Try-Default", "Try-Targeted"
]
total_time_data = [
    1432.00,    # Ignore-Default (noop_default)
    1325.78,    # Ignore-Targeted (noop_targeted)
    1326.04,    # Require-Default (strict_default)
    1244.78,    # Require-Targeted (strict_targeted)
    1295.31,    # Try-Default (fit_default)
    1208.91     # Try-Targeted (fit_targeted)
]
err_count_data = [85, 47, 84, 43, 81, 45]

light_colors = [
    "#aec7e8", "#b5d99c", "#ff9896",
    "#ffbb78", "#c5b0d5", "#c49c94"
]


fig, ax = plt.subplots(figsize=(12, 8))
fig.suptitle("", fontsize=16, y=0.98, weight="light")
plt.subplots_adjust(left=0.12, right=0.95, top=0.9, bottom=0.2)


bar_width = 0.5  
x = np.linspace(0, 3, len(series_names))  


bars = ax.bar(
    x, total_time_data,
    width=bar_width,
    color=light_colors,
    edgecolor="#666666",
    linewidth=0.8
)

for bar, err_count in zip(bars, err_count_data):
    height = bar.get_height()
    ax.text(
        bar.get_x() + bar.get_width()/2,
        height + max(total_time_data)*0.01,
        str(err_count),
        ha="center", va="bottom",
        fontsize=12, color="#333333", weight="bold"
    )


ax.set_xticks(x)
ax.set_xticklabels(series_names, fontsize=11, rotation=15, ha="right")

ax.set_ylabel("Elapsed Time (in minutes)", fontsize=14, weight="light", color="#333333")
ax.set_ylim(0, max(total_time_data) * 1.1)
ax.yaxis.set_major_formatter(plt.FuncFormatter(lambda x, p: f"{x:,.1f}"))

ax.spines['top'].set_visible(False)
ax.spines['right'].set_visible(False)
ax.spines['left'].set_color("#666666")
ax.spines['bottom'].set_color("#666666")


save_path = "overview_sv-benchmarks_all.png"
plt.savefig(save_path, dpi=300, bbox_inches="tight", facecolor="white")


plt.show()