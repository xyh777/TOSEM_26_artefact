import matplotlib.pyplot as plt
import numpy as np
import matplotlib.patches as mpatches
from matplotlib.lines import Line2D
from matplotlib.font_manager import FontProperties
import pandas as pd  # For reading XLSX files

# ---------------------- 1. Read and Process Data from XLSX File ----------------------
# Path to your XLSX file
xlsx_path = '/home/xyh/Desktop/Combine-SA-SE/experiment_results/results_all_seeds_1_14.xlsx'
print(f"📄 Reading XLSX file: {xlsx_path}")
df = pd.read_excel(xlsx_path)
print(f"✅ File read successfully, table shape: {df.shape} (rows × columns)")

# Configuration
seeds = ["5489", "1248143", "7370004", "16344363", "8994709"]  # Seed order as in original script
series_names = ["Ignore-Default", "Require-Default"]
# Column name mapping (table column prefix → chart series)
column_mapping = {
    "Ignore-Default": "noop_default_Duration_",
    "Require-Default": "strict_default_Duration_"
}

# Initialize data storage
data = {seed: [] for seed in seeds}

# Process each seed
for seed in seeds:
    print(f"\n🔹 Processing seed: {seed}")
    
    # Get column names for current seed
    col_ignore = column_mapping["Ignore-Default"] + seed
    col_require = column_mapping["Require-Default"] + seed
    
    # Check if columns exist
    if col_ignore not in df.columns or col_require not in df.columns:
        print(f"⚠️ Columns not found for seed {seed}: {col_ignore} / {col_require}")
        data[seed] = [0, 0]
        continue
    
    # Extract valid numeric data (remove NaN/non-numeric values)
    df_seed = df[[col_ignore, col_require]].copy()
    df_seed = df_seed.apply(pd.to_numeric, errors='coerce').dropna()
    
    # Filter rows where BOTH columns are < 7200
    mask_below_7200 = (df_seed[col_ignore] < 7200) & (df_seed[col_require] < 7200)
    df_filtered = df_seed[mask_below_7200]
    
    print(f"   - Total valid rows: {len(df_seed)}")
    print(f"   - Rows with both values < 7200: {len(df_filtered)}")
    
    # Calculate sum and convert to minutes (sum seconds / 60)
    sum_ignore = df_filtered[col_ignore].sum()
    sum_require = df_filtered[col_require].sum()
    
    minutes_ignore = round(sum_ignore / 60, 5)  # Keep 5 decimal places (match original format)
    minutes_require = round(sum_require / 60, 5)
    
    print(f"   - Ignore-Default total: {sum_ignore:.2f}s → {minutes_ignore} minutes")
    print(f"   - Require-Default total: {sum_require:.2f}s → {minutes_require} minutes")
    
    # Store results
    data[seed] = [minutes_ignore, minutes_require]

# Print final data summary
print("\n" + "="*80)
print("📊 Final Calculated Data")
print("="*80)
for seed, values in data.items():
    print(f"   {seed}: Ignore-Default={values[0]}, Require-Default={values[1]}")

# ---------------------- 2. Subplot Layout (preserved original logic) ----------------------
light_colors = ["#aec7e8", "#b5d99c"]

fig, axes = plt.subplots(1, 5, figsize=(12, 6), sharey=True)
fig.suptitle("", fontsize=16, y=0.98, weight="light")
# Adjust bottom margin to 0.2 for category labels, keep wspace tight
plt.subplots_adjust(left=0.12, right=0.95, top=0.9, bottom=0.2, wspace=0.05)

n_series = len(series_names)
bar_width = 0.1
x = np.arange(1)

# ---------------------- 3. Plot Chart (preserved original logic) ----------------------
for i, category in enumerate(seeds):  # Use processed seeds list
    ax = axes[i]
    values = data[category]
    for j in range(n_series):
        offset = bar_width * (j - (n_series - 1) / 2)
        ax.bar(
            x + offset, values[j], 
            width=bar_width, 
            color=light_colors[j],
            edgecolor="#666666",
            linewidth=0.6,
            label=series_names[j] if i == 0 else ""
        )
    ax.axis('off')
    # Adjust category label position (y=-0.05 closer to bars)
    ax.text(0.5, -0.05, category, ha='center', va='top', fontsize=11, weight="light", 
            transform=ax.transAxes)

# ---------------------- 4. Add Global Border (preserved original logic) ----------------------
ax_left = axes[0].get_position().x0
ax_right = axes[-1].get_position().x1
ax_bottom = axes[0].get_position().y0
ax_top = axes[0].get_position().y1

border = mpatches.Rectangle(
    (ax_left - 0.02, ax_bottom - 0.02),
    ax_right - ax_left + 0.04,
    ax_top - ax_bottom + 0.04,
    linewidth=1.2,
    edgecolor="#666666",
    facecolor='none',
    transform=fig.transFigure
)
fig.patches.append(border)

# ---------------------- 5. Add Ticks and Horizontal Dashed Lines (preserved original logic) ----------------------
# Y-axis label (moved left to 0.03 to avoid overlap with ticks)
fig.text(
    0.03, 0.5, "Elapsed Time (in minutes)", 
    va="center", rotation="vertical", fontsize=13, weight="light", color="#333333"
)

# Tick settings (0/1000/2000)
target_ticks = [0, 1000, 2000]  
y_min, y_max = 0, 2500  
axes[0].set_ylim(y_min, y_max)
y_range = y_max - y_min

for tick in target_ticks:
    tick_y = (tick - y_min) / y_range * (ax_top - ax_bottom) + ax_bottom
    # Tick text (adjusted x position for better alignment)
    fig.text(
        ax_left - 0.025,
        tick_y,
        str(tick),
        va="center", ha="right", fontsize=12, weight="light", color="#333333"
    )
    # Tick line
    tick_line = Line2D(
        [ax_left - 0.01, ax_left],
        [tick_y, tick_y],
        color="#666666", linewidth=0.8,
        transform=fig.transFigure
    )
    fig.add_artist(tick_line)
    # Horizontal dashed line
    horizontal_line = Line2D(
        [ax_left - 0.01, ax_right + 0.01],
        [tick_y, tick_y],
        color="#999999", linewidth=0.8, linestyle='--', alpha=0.8,
        transform=fig.transFigure
    )
    fig.add_artist(horizontal_line)

# ---------------------- 6. Legend (preserved original logic) ----------------------
legend_font = FontProperties(size=20, weight='light')
handles, labels = axes[0].get_legend_handles_labels()
legend = fig.legend(
    handles, labels,
    loc="upper right",
    bbox_to_anchor=(0.98, 0.95),
    ncol=2,
    prop=legend_font
)
for text in legend.get_texts():
    text.set_color("#333333")

# ---------------------- 7. Save Image ----------------------
save_path = "overview_common_bug_elapsed.png"
plt.savefig(save_path, dpi=300, bbox_inches="tight", facecolor="white")
print(f"\n✅ Adjusted chart saved to: {save_path}")

plt.show()