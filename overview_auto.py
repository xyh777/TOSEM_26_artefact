import matplotlib.pyplot as plt
import numpy as np
import matplotlib.patches as mpatches
from matplotlib.lines import Line2D
from matplotlib.font_manager import FontProperties
import pandas as pd  # For reading XLSX files
import re  # For parsing key information from column names

# ---------------------- 1. Read and Process Data from XLSX File ----------------------
# Read the uploaded XLSX file
xlsx_path = '/home/xyh/Desktop/Combine-SA-SE/experiment_results/results_all_seeds_1_14.xlsx'
print(f"📄 Reading XLSX file: {xlsx_path}")
df = pd.read_excel(xlsx_path)
print(f"✅ File read successfully, table shape: {df.shape} (rows × columns)")
print(f"📋 Column names preview: {df.columns.tolist()[:10]}... (first 10 columns only)\n")

# Core mapping rules
mode_map = {
    'noop': 'Ignore',
    'fit': 'Try',
    'strict': 'Require'
}
type_map = {
    'default': 'Default',
    'targeted': 'Targeted'
}
# Seed list (extracted from column names, excluding Origin)
seeds = [5489, 1248143, 7370004, 8994709, 16344363]
categories = ["Origin"] + [str(seed) for seed in seeds]  # X-axis categories (Origin + seeds)
# Chart series names (corresponding to mapped dimensions)
series_names = [
    "Ignore-Default", "Ignore-Targeted", 
    "Require-Default", "Require-Targeted",
    "Try-Default", "Try-Targeted",
]

# Initialize data storage dictionaries
data = {category: [] for category in categories}  # Stores total time (minutes)
error_data = {category: [] for category in categories}  # Stores count of values < 7200

# 1.1 Process Origin data (detailed intermediate output)
print("="*80)
print("📊 Processing Origin Data (Manual Input)")
print("="*80)
origin_data = [1220.50, 233, 3421.00, 3210.75, 1016.25, 248.67]  # Original Origin time (seconds)
origin_error = [37.25, 40.75, 15.00, 15.00, 32.75, 30.50]       # Original Origin error
# Output Origin raw data
for i, series in enumerate(series_names):
    print(f"  {series}: Raw time(seconds)={origin_data[i]}, Raw error={origin_error[i]}")
data["Origin"] = [val for val in origin_data]  # Keep in seconds (your modified logic)
error_data["Origin"] = origin_error
print(f"✅ Origin final data: Time={data['Origin']}, Error={error_data['Origin']}\n")

# 1.2 Process seed column data (extracted from table with detailed intermediate output)
print("="*80)
print("📊 Processing Seed Column Data (Extracted from Table)")
print("="*80)
for seed in seeds:
    seed_str = str(seed)
    print(f"\n🔹 Processing seed: {seed}")
    # Extract data for each series in order (consistent with series_names)
    for j, series in enumerate(series_names):
        # Reverse-map series name to table column keywords (e.g., "Ignore-Default" → mode=noop, type=default)
        mode_key = [k for k, v in mode_map.items() if v in series][0]
        type_key = [k for k, v in type_map.items() if v in series][0]
        # Construct table column name (e.g., noop_default_Duration_5489)
        col_name = f"{mode_key}_{type_key}_Duration_{seed}"
        print(f"\n  📌 Series: {series} → Table column name: {col_name}")
        
        # Extract valid data from the column (exclude NaN and non-numeric values)
        if col_name in df.columns:
            col_data = df[col_name].dropna()  # Remove NaN values
            col_data = pd.to_numeric(col_data, errors='coerce').dropna()  # Convert to numeric and remove non-numeric
            print(f"    - Column exists, number of valid data points: {len(col_data)}")
            print(f"    - Data preview: {col_data.tolist()[:5]}... (first 5 points only)")
        else:
            col_data = pd.Series([])  # Empty series if column doesn't exist
            print(f"    - Column does not exist, number of valid data points: 0")
        
        # Calculate total time (seconds) → convert to minutes (2 decimal places)
        total_seconds = col_data.sum()
        total_minutes = round(total_seconds / 60, 2)
        print(f"    - Total time(seconds): {total_seconds:.2f} → Converted to minutes: {total_minutes:.2f}")
        data[seed_str].append(total_minutes)
        
        # Calculate error data: count of values < 7200 in the column (integer)
        count_below_7200 = len(col_data[col_data < 7200])
        print(f"    - Count of values < 7200: {count_below_7200} (out of {len(col_data)} valid data points)")
        error_data[seed_str].append(count_below_7200)
    
    print(f"✅ Final data for seed {seed}:")
    print(f"    Time data(minutes): {data[seed_str]}")
    print(f"    Error data(count): {error_data[seed_str]}")

# ---------------------- Output Final Summary Results ----------------------
print("\n" + "="*80)
print("📊 Final Summary Results")
print("="*80)
print("\n🔍 Final data dictionary (Total time, unit: minutes):")
for cat, vals in data.items():
    print(f"  {cat}: {vals}")

print("\n🔍 Final error_data dictionary (Count of values < 7200):")
for cat, vals in error_data.items():
    print(f"  {cat}: {vals}")

# ---------------------- 2. Subplot Layout (fully preserved logic) ----------------------
light_colors = [
    "#aec7e8",  # Light blue
    "#b5d99c",  # Light green
    "#ff9896",  # Light red
    "#ffbb78",  # Light orange
    "#c5b0d5",  # Light purple
    "#c49c94",  # Light brown
    "#f7b6d3"   # Light pink
]

fig, axes = plt.subplots(1, 6, figsize=(15, 6), sharey=True)
fig.suptitle("", fontsize=16, y=0.98, weight="light")
# Fine-tune bottom margin to leave space for subplot titles, keep wspace unchanged
plt.subplots_adjust(left=0.12, right=0.95, top=0.9, bottom=0.2, wspace=0.05)

n_series = len(series_names)
bar_width = 0.1
x = np.arange(1)

# ---------------------- 3. Plot Chart (fully preserved logic) ----------------------
for i, category in enumerate(categories):
    ax = axes[i]
    values = data[category]
    errors = error_data[category]
    
    for j in range(n_series):
        offset = bar_width * (j - (n_series - 1) / 2)
        # Plot bars
        ax.bar(
            x + offset, values[j], 
            width=bar_width, 
            color=light_colors[j],
            edgecolor="#666666",
            linewidth=0.6,
            label=series_names[j] if i == 0 else ""
        )
        # Extract error data
        if isinstance(errors[0], list):
            error_value = errors[0][j] if errors[0][j] != 0 else errors[1][j]
        else:
            error_value = errors[j]
        # Annotate error value on top of the bar
        ax.text(
            x + offset, values[j] + max(values)*0.02, 
            str(error_value), ha="center", fontsize=8, color="#333333"
        )
    
    # Hide subplot axes
    ax.axis('off')
    # Key modification: Move title to the bottom, set pad=5 (spacing), y=-0.1 (vertical position in subplot)
    ax.set_title(category, fontsize=12, pad=5, weight="light", y=-0.1)

# ---------------------- 4. Add Global Border (fully preserved logic) ----------------------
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

# ---------------------- 5. Add Ticks and Horizontal Dashed Lines (fully preserved logic) ----------------------
# Global Y-axis label
fig.text(
    0.05, 0.5, "Total Time (in minutes)", 
    va="center", rotation="vertical", fontsize=14, weight="light", color="#333333"
)

# Manual ticks including 0
target_ticks = [0, 1000, 2000, 3000]  
y_min, y_max = 0, 3500  
axes[0].set_ylim(y_min, y_max)

y_range = y_max - y_min
for tick in target_ticks:
    tick_y = (tick - y_min) / y_range * (ax_top - ax_bottom) + ax_bottom
    # Tick text
    fig.text(
        ax_left - 0.03,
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
    # Horizontal line: solid for 0 tick, dashed for others
    linestyle = '-' if tick == 0 else '--'
    horizontal_line = Line2D(
        [ax_left - 0.01, ax_right + 0.01],
        [tick_y, tick_y],
        color="#666666", linewidth=0.8, linestyle=linestyle, alpha=0.8,
        transform=fig.transFigure
    )
    fig.add_artist(horizontal_line)

# ---------------------- 6. Legend Settings (fully preserved logic) ----------------------
legend_font = FontProperties(size=17, weight='light')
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
save_path = "overview_bug_elapsed.png"
plt.savefig(save_path, dpi=300, bbox_inches="tight", facecolor="white")
print(f"✅ Chart saved to: {save_path}")

plt.show()