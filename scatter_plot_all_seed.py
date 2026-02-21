import pandas as pd
import matplotlib.pyplot as plt
from matplotlib.ticker import FuncFormatter
from matplotlib.gridspec import GridSpec

# ---------------------- 全局配置 ----------------------
src_file = "/home/xyh/Desktop/Combine-SA-SE/experiment_results/results_all_seeds_1_14.xlsx"
figsize = (28, 18)  # 增加高度，缓解垂直拥挤
scatter_color = '#FFD700'
edge_color = 'black'
alpha = 0.7
s = 60
linewidths = 1.2
grid_alpha = 0.7
dpi = 300
xylim = (-60, 2*60*60 + 60)

label_font = {'size': 24, 'color': '#333333'}
tick_font = {'size': 11}  # 略微增大刻度字体，但保持清晰
title_font = {'size': 13, 'weight': 'bold', 'color': '#333333'}

# ---------------------- 案例配置 ----------------------
cases = [
    ("D, P",
     ['csplit_685', 'cut_358', 'env_837', 'ln_147', 'ln_158', 'ln_194-351', 'ln_608-147', 'split_664', 'uniq_257-267-292', 'uniq_292', 'uniq_345-292'],
     "5489", "5489"),
    ("V, AH",
     ['csplit_685', 'cut_358', 'env_837', 'ln_147', 'ln_158', 'ln_194-351', 'ln_608-147', 'split_660-688', 'uniq_257-267-292', 'uniq_292', 'uniq_345-292'],
     "1248143", "1248143"),
    ("AN, AZ",
     ['csplit_685', 'cut_358', 'env_837', 'ln_147', 'ln_158', 'ln_194-351', 'ln_608-147', 'uniq_257-267-292', 'uniq_292', 'uniq_345-292'],
     "7370004", "7370004"),
    ("BF, BR",
     ['csplit_685', 'cut_358', 'env_837', 'ln_147', 'ln_158', 'ln_194-351', 'ln_608-147', 'split_235', 'uniq_257-267-292', 'uniq_292', 'uniq_345-292'],
     "8994709", "8994709"),
    ("BX, CJ",
     ['csplit_685', 'cut_358', 'env_837', 'ln_147', 'ln_158', 'ln_194-351', 'ln_608-147', 'split_660-688', 'uniq_257-267-292', 'uniq_292', 'uniq_345-292'],
     "16344363", "16344363")
]

# ---------------------- 读取行名 ----------------------
row_names = pd.read_excel(src_file, usecols="A", header=None, skiprows=1).iloc[:, 0]

# ---------------------- 秒转 HH:MM:SS 格式化器 ----------------------
def seconds_to_hms(seconds, pos):
    hours = int(seconds // 3600)
    minutes = int((seconds % 3600) // 60)
    secs = int(seconds % 60)
    return f"{hours:02}:{minutes:02}:{secs:02}"
hms_formatter = FuncFormatter(seconds_to_hms)

# ---------------------- 创建画布：统一尺寸 + 金字塔对齐 ----------------------
fig = plt.figure(figsize=figsize)

# 使用 2 行 8 列网格，确保所有子图物理尺寸一致
gs = GridSpec(
    nrows=2,
    ncols=8,
    figure=fig,
    hspace=0.25,   # 增大行间距（原0.25）
    wspace=0.4,   # 👈 关键：增大列间距，防止 y 轴标签重叠（原0.12）
    left=0.07,     # 左边距稍增，避免最左图 y 标签被裁
    right=0.93,    # 右边距保留空间
    top=0.88,
    bottom=0.16
)

# 底层三个子图（各占2列）
ax3 = fig.add_subplot(gs[1, 1:3])  # 左
ax4 = fig.add_subplot(gs[1, 3:5])  # 中
ax5 = fig.add_subplot(gs[1, 5:7])  # 右

# 顶层两个子图（各占2列，精准居中）
ax1 = fig.add_subplot(gs[0, 2:4])  # 在 ax3 & ax4 上方
ax2 = fig.add_subplot(gs[0, 4:6])  # 在 ax4 & ax5 上方

axes = [ax1, ax2, ax3, ax4, ax5]

# 统一刻度（每30分钟一个刻度）
xticks = [0, 1800, 3600, 5400, 7200]
yticks = [0, 1800, 3600, 5400, 7200]

# ---------------------- 循环绘图 ----------------------
for idx, (cols, tri_names, case_label, _) in enumerate(cases):
    ax = axes[idx]
    df = pd.read_excel(src_file, usecols=cols, header=None, skiprows=1)
    
    x_seconds = pd.to_numeric(df.iloc[:, 0], errors='coerce').dropna()
    y_seconds = pd.to_numeric(df.iloc[:, 1], errors='coerce').dropna()
    
    min_len = min(len(x_seconds), len(y_seconds), len(row_names))
    x_seconds = x_seconds[:min_len]
    y_seconds = y_seconds[:min_len]
    curr_row_names = row_names[:min_len]
    
    circle_x, circle_y = [], []
    triangle_x, triangle_y = [], []
    for i, (x, y) in enumerate(zip(x_seconds, y_seconds)):
        if curr_row_names.iloc[i] in tri_names:
            triangle_x.append(x)
            triangle_y.append(y)
        else:
            circle_x.append(x)
            circle_y.append(y)
    
    ax.scatter(circle_x, circle_y, color=scatter_color, edgecolor=edge_color,
               alpha=alpha, s=s, linewidths=linewidths)
    ax.scatter(triangle_x, triangle_y, color=scatter_color, edgecolor=edge_color,
               alpha=alpha, s=s, linewidths=linewidths, marker='^')
    
    max_val = max(max(x_seconds, default=0), max(y_seconds, default=0))
    ax.plot([0, max_val], [0, max_val], color='black', linestyle='--', linewidth=1)
    
    ax.set_title(case_label, **title_font, pad=10)
    ax.grid(True, linestyle="--", alpha=grid_alpha)
    ax.set_xlim(xylim)
    ax.set_ylim(xylim)
    ax.xaxis.set_major_formatter(hms_formatter)
    ax.yaxis.set_major_formatter(hms_formatter)
    ax.tick_params(axis='both', **tick_font)

# ---------------------- 全局坐标轴标签 ----------------------
fig.text(0.5, 0.02,
         "Ignore mode after we implement control flow analysis (HH:MM:SS)",
         ha='center', va='center', **label_font)
fig.text(0.04, 0.5,
         "Require mode after we implement control flow analysis (HH:MM:SS)",
         ha='center', va='center', rotation=90, **label_font)

# ---------------------- 保存与显示 ----------------------
save_path = "last_debug_strict_default_debug_ignore_default_scatter_combine.png"
plt.savefig(save_path, dpi=dpi, bbox_inches='tight', facecolor='white')
print(f"组合散点图已保存至：{save_path}")

plt.show()