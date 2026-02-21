import matplotlib.pyplot as plt
import numpy as np
import matplotlib.patches as mpatches
from matplotlib.lines import Line2D
from matplotlib.font_manager import FontProperties
import pandas as pd
import re

# ---------------------- 1. Configuration & Utility Functions ----------------------
prefix_mapping = {
    "noop_default": "Ignore-Default",
    "noop_targeted": "Ignore-Targeted",
    "strict_default": "Require-Default",
    "strict_targeted": "Require-Targeted",
    "fit_default": "Try-Default",
    "fit_targeted": "Try-Targeted"
}
series_names = [
    "Ignore-Default", "Ignore-Targeted", "Require-Default",
    "Require-Targeted", "Try-Default", "Try-Targeted"
]
light_colors = [
    "#aec7e8",  # Light blue
    "#b5d99c",  # Light green
    "#ff9896",  # Light red
    "#ffbb78",  # Light orange
    "#c5b0d5",  # Light purple
    "#c49c94",  # Light brown
    "#f7b6d3"   # Light pink
]
TWO_HOURS_SEC = 2 * 3600

def parse_elapsed_time(time_str):
    """Parse Elapsed: 00:35:53 to total seconds, return None if parsing fails"""
    print(f"[DEBUG] Parsing time string: '{time_str}' (type: {type(time_str)})")
    try:
        time_part = re.search(r'Elapsed:\s*(\d+:\d+:\d+)', str(time_str)).group(1)
        h, m, s = map(int, time_part.split(':'))
        total_seconds = h * 3600 + m * 60 + s
        result = round(total_seconds, 2)
        print(f"[DEBUG] Parsing succeeded: {time_part} → {result} seconds")
        return result
    except (AttributeError, ValueError, IndexError):
        print(f"[DEBUG] Parsing failed: Not a valid Elapsed time format")
        return None

def extract_data_from_excel(excel_path):
    """Extract data from Excel: return (average seconds, count < 2h), with full DEBUG logs"""
    print(f"\n[DEBUG] Starting to read Excel file: {excel_path}")
    try:
        df = pd.read_excel(excel_path, engine='openpyxl')
        print(f"[DEBUG] Excel read successfully, data shape: {df.shape} (rows × columns)")
    except Exception as e:
        print(f"[DEBUG] Excel read failed: {str(e)}")
        return {}, {}
    
    print(f"\n[DEBUG] All column names in Excel (total {len(df.columns)} columns):")
    for idx, col in enumerate(df.columns):
        print(f"  [{idx}] {col} (type: {type(col)})")
    
    avg_seconds = {}
    count_below_2h = {}
    col_pattern = re.compile(r'^(.+?)_Elapsed_(\d+)$')
    print(f"\n[DEBUG] Regular expression used: {col_pattern.pattern}")
    print(f"[DEBUG] Supported prefix mappings: {prefix_mapping}")
    print(f"[DEBUG] Statistics threshold: count of samples less than {int(TWO_HOURS_SEC/3600)} hours ({TWO_HOURS_SEC} seconds)")
    
    matched_cols = 0
    unmatched_cols = 0

    for col in df.columns:
        print(f"\n[DEBUG] Processing column name: '{col}'")
        match = col_pattern.match(str(col))
        if not match:
            unmatched_cols += 1
            print(f"[DEBUG] Column name matching failed → Does not match regex format")
            continue
        
        matched_cols += 1
        prefix, category = match.group(1), match.group(2)
        print(f"[DEBUG] Column name matching succeeded → Prefix: '{prefix}', Category: '{category}'")
        if prefix not in prefix_mapping:
            print(f"[DEBUG] Prefix '{prefix}' not in mapping table, skipping")
            continue
        
        series_name = prefix_mapping[prefix]
        series_idx = series_names.index(series_name)
        print(f"[DEBUG] Prefix mapping → Series name: '{series_name}', Index: {series_idx}")
        
        col_data = df[col].dropna()
        print(f"[DEBUG] Reading data from column '{col}' (first 5 rows): {col_data.head().tolist()}")
        print(f"[DEBUG] Data volume after removing null values: {len(col_data)} rows")
        parsed_sec = [v for v in [parse_elapsed_time(val) for val in col_data] if v is not None]
        print(f"[DEBUG] Valid parsed seconds data: {parsed_sec} (total {len(parsed_sec)} valid values)")
        
        for d in [avg_seconds, count_below_2h]:
            if category not in d:
                d[category] = [0.0 if d is avg_seconds else 0 for _ in series_names]
        if not parsed_sec:
            print(f"[DEBUG] No valid parsed values for this column, filling with default 0")
            continue
        
        avg_val = np.mean(parsed_sec)
        count_val = len([s for s in parsed_sec if s < TWO_HOURS_SEC])
        print(f"[DEBUG] Calculation results for this column → Average seconds: {avg_val:.2f}, Count < 2h: {count_val}")
        
        avg_seconds[category][series_idx] = avg_val
        count_below_2h[category][series_idx] = count_val
        print(f"[DEBUG] Filling category '{category}' series {series_idx} → Average: {avg_val:.2f}, Count: {count_val}")
    
    print(f"\n[DEBUG] Column name matching statistics → Matched: {matched_cols} columns, Unmatched: {unmatched_cols} columns")
    sorted_categories = sorted(avg_seconds.keys(), key=lambda x: int(x) if x.isdigit() else x)
    sorted_avg = {c: avg_seconds[c] for c in sorted_categories}
    sorted_count = {c: count_below_2h[c] for c in sorted_categories}
    
    print(f"\n[DEBUG] Final extracted data (unit: seconds):")
    for cat in sorted_categories:
        print(f"  Category '{cat}': Average seconds={sorted_avg[cat]}, Count < 2h={sorted_count[cat]}")
    if not sorted_categories:
        print(f"  No valid data extracted!")
    
    return sorted_avg, sorted_count

# ---------------------- 2. Read Excel Data ----------------------
excel_path = "/home/xyh/Desktop/Combine-SA-SE/experiment_results/results_all_seeds_1_14.xlsx"
data_avg, data_count = extract_data_from_excel(excel_path)
categories = list(data_avg.keys())
n_categories = len(categories)
n_series = len(series_names)

print(f"\n[DEBUG] Data extraction completed → Number of categories: {n_categories}, Number of series: {n_series}")
print(f"[DEBUG] Category list: {categories}")

# ---------------------- 3. Core Plotting Logic ----------------------
if n_categories == 0:
    print("[DEBUG] No valid data, skipping plotting")
else:
    print(f"\n[DEBUG] Starting plotting → Number of subplots: {n_categories}, Bar annotations: Count < 2h (no error bars)")
    fig, axes = plt.subplots(1, n_categories, figsize=(1.5*n_categories, 6), sharey=True)
    fig.suptitle("", fontsize=16, y=0.98, weight="light")
    plt.subplots_adjust(left=0.12, right=0.95, top=0.88, bottom=0.2, wspace=0.05)  # Reduce top to 0.88 for adjusted legend space

    bar_width = 0.1
    x = np.arange(1)
    for i, category in enumerate(categories):
        ax = axes[i] if n_categories > 1 else axes
        vals_avg = data_avg[category]
        vals_count = data_count[category]
        print(f"[DEBUG] Plotting category '{category}' → Average seconds: {vals_avg}, Annotation count: {vals_count}")

        for j in range(n_series):
            offset = bar_width * (j - (n_series - 1) / 2)
            ax.bar(
                x + offset, vals_avg[j],
                width=bar_width,
                color=light_colors[j],
                edgecolor="#666666",
                linewidth=0.6,
                label=series_names[j] if i == 0 else ""
            )
            if vals_avg[j] > 0:
                ax.text(
                    x + offset, vals_avg[j] + max(vals_avg)*0.02,
                    f"{vals_count[j]}",
                    ha="center", va="bottom",
                    fontsize=9, color="#333333", weight="medium"
                )

        ax.axis('off')
        ax.text(0.5, -0.05, category, ha='center', va='top', fontsize=11, weight="light", 
                transform=ax.transAxes)

    # ---------------------- 4. Global Styling: Border, Y-axis, Ticks ----------------------
    ax_left = axes[0].get_position().x0 if n_categories > 1 else axes.get_position().x0
    ax_right = axes[-1].get_position().x1 if n_categories > 1 else axes.get_position().x1
    ax_bottom = axes[0].get_position().y0 if n_categories > 1 else axes.get_position().y0
    ax_top = axes[0].get_position().y1 if n_categories > 1 else axes.get_position().y1

    border = mpatches.Rectangle(
        (ax_left - 0.02, ax_bottom - 0.02),
        ax_right - ax_left + 0.04,
        ax_top - ax_bottom + 0.04,
        linewidth=1.2, edgecolor="#666666", facecolor='none',
        transform=fig.transFigure
    )
    fig.patches.append(border)

    fig.text(
        0.01, 0.5, "Elapsed Time (in minutes)",
        va="center", rotation="vertical", fontsize=13, weight="light", color="#333333"
    )

    all_avg_vals = [v for vals in data_avg.values() for v in vals]
    y_max = max(all_avg_vals) if all_avg_vals else TWO_HOURS_SEC
    y_max = np.ceil(y_max * 1.1)
    y_min = 0
    if y_max >= 30000:
        target_ticks = [0, 10000, 20000, 30000]
    elif y_max >= 15000:
        target_ticks = [0, 5000, 10000, 15000]
    elif y_max >= 7200:
        target_ticks = [0, 2000, 4000, 7200]
    else:
        target_ticks = [0, 1000, 2000, 3000, 4000, 5000, 6000]
    axes[0].set_ylim(y_min, y_max) if n_categories > 1 else axes.set_ylim(y_min, y_max)

    y_range = y_max - y_min
    for tick in target_ticks:
        if tick > y_max:
            continue
        tick_y = (tick - y_min) / y_range * (ax_top - ax_bottom) + ax_bottom
        fig.text(
            ax_left - 0.025, tick_y, str(tick),
            va="center", ha="right", fontsize=12, weight="light", color="#333333"
        )
        fig.add_artist(Line2D(
            [ax_left - 0.01, ax_left], [tick_y, tick_y],
            color="#666666", linewidth=0.8, transform=fig.transFigure
        ))
        fig.add_artist(Line2D(
            [ax_left - 0.01, ax_right + 0.01], [tick_y, tick_y],
            color="#999999", linewidth=0.8, linestyle='--', alpha=0.8, transform=fig.transFigure
        ))

    # ---------------------- 5. Legend Configuration [Fix parameter errors + Move up + Independent border] ----------------------
    legend_font = FontProperties(size=9, weight='light')
    handles, labels = axes[0].get_legend_handles_labels() if n_categories > 1 else axes.get_legend_handles_labels()
    legend = fig.legend(
        handles, labels,
        loc="upper right",
        bbox_to_anchor=(0.98, 0.98),  # Move y from 0.95 up to 0.98, away from chart border
        ncol=2, 
        prop=legend_font,
        frameon=True,  # Enable legend frame
        facecolor='white',  # White background for legend frame
        edgecolor='#666666',  # Legend frame border color (matching chart border)
        # Remove unsupported linewidth parameter ↓
        borderpad=0.8,  # Internal padding of legend frame
        labelspacing=0.5,  # Vertical spacing between legend items
        columnspacing=1.2  # Horizontal spacing between legend columns
    )
    # Set legend border line width separately (compatible with all matplotlib versions)
    legend.get_frame().set_linewidth(0.8)
    # Set legend text color
    for text in legend.get_texts():
        text.set_color("#333333")

    # ---------------------- 6. Save Image ----------------------
    save_path = "trace_diviation_elapsed_time_seconds_count.png"
    plt.savefig(save_path, dpi=300, bbox_inches="tight", facecolor="white")
    print(f"\n[DEBUG] Chart saved to: {save_path}")
    print(f"[DEBUG] Chart explanation: Bar height = average elapsed time (total seconds), single number above bar = count of samples < 2 hours in this column")
    plt.show()