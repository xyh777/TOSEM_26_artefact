import os
import re
from datetime import datetime, timedelta
from collections import defaultdict

# ===================== Configurable Options =====================
SHOW_ONLY_NON_1H = False  # Show all samples (including default 1 hour)
# ================================================================

# Target root directory list
TARGET_DIRS = [
    "memsafety",
    "list-ext-properties",
    "ldv-memsafety",
    "ldv-memsafety-bitfields",
    "termination-memory-linkedlists",
    "termination-recursive-malloc",
    "array-memsafety",
    "array-examples",
    "array-memsafety-realloc",
    "termination-dietlibc",
    "termination-memory-alloca",
    "loops",
    "loops-crafted-1",
    "ntdrivers-simplified",
    "ldv-regression",
    "recursive-with-pointer",
    "reducercommutativity",
    "array-patterns",
    "array-cav19",
    "bitvector",
    "float-benchs",
    "verifythis",
    "termination-crafted",
    "list-properties",
    "memsafety-ext3",
    "list-ext2-properties",
    # "openssl-simplified",
    # "systemc",
    # "combinations",
    # "hardness-nfm22"
]

# Regular expressions
START_TIME_PATTERN = re.compile(r"Started: (\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2})")
END_TIME_PATTERN = re.compile(r"terminateStateOnError Time: (\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2})")
CONFIG_PATTERN = re.compile(r".*?_([a-zA-Z]+)_([a-zA-Z]+)_CSA_debug_10_0_5489$")
# Add: Regex to match Elapsed: HH:MM:SS format
ELAPSED_TIME_PATTERN = re.compile(r"Elapsed: (\d{2}):(\d{2}):(\d{2})")

# Reconstruct statistics dictionary: add err file folder count dimension
# Structure: root_dir_stats[root_dir][config] = [total_minutes, folder_count, err_folder_count]
root_dir_stats = defaultdict(lambda: defaultdict(lambda: [0.0, 0, 0]))
# Global statistics dictionary (add err_folder_count dimension)
global_stats = defaultdict(lambda: [0.0, 0, 0])

def parse_time(time_str):
    """Parse time string to datetime object"""
    try:
        return datetime.strptime(time_str, "%Y-%m-%d %H:%M:%S")
    except ValueError:
        return None

def timedelta_to_minutes(td):
    """Convert timedelta to minutes (2 decimal places)"""
    total_seconds = td.total_seconds()
    total_minutes = total_seconds / 60
    return round(total_minutes, 2)

def get_start_time(info_file_path):
    """Extract start time from info file"""
    if not os.path.exists(info_file_path):
        return None
    with open(info_file_path, 'r', encoding='utf-8', errors='ignore') as f:
        for line in f:
            match = START_TIME_PATTERN.search(line)
            if match:
                return parse_time(match.group(1))
    return None

def get_elapsed_time_from_info(info_file_path):
    """Add: Extract Elapsed: HH:MM:SS time from info file, return minutes (None if failed)"""
    if not os.path.exists(info_file_path):
        return None
    
    with open(info_file_path, 'r', encoding='utf-8', errors='ignore') as f:
        for line in f:
            match = ELAPSED_TIME_PATTERN.search(line)
            if match:
                hours = int(match.group(1))
                minutes = int(match.group(2))
                seconds = int(match.group(3))
                # Convert to total minutes (2 decimal places)
                total_minutes = hours * 60 + minutes + seconds / 60
                return round(total_minutes, 2)
    return None

def has_err_file(folder_path):
    """Add: Check if .ptr.err or .free.err files exist in the folder, return boolean"""
    if not os.path.isdir(folder_path):
        return False
    for file_name in os.listdir(folder_path):
        if file_name.endswith(('.ptr.err', '.free.err')):
            return True
    return False

def get_end_time(folder_path):
    """Extract end time from .err file"""
    if not os.path.isdir(folder_path):
        return None
    for file_name in os.listdir(folder_path):
        if file_name.endswith(('.ptr.err', '.free.err')):
            file_path = os.path.join(folder_path, file_name)
            with open(file_path, 'r', encoding='utf-8', errors='ignore') as f:
                for line in f:
                    match = END_TIME_PATTERN.search(line)
                    if match:
                        return parse_time(match.group(1))
            return None
    return None

def extract_config(folder_name):
    """Extract configuration info (fit_type, target_type)"""
    match = CONFIG_PATTERN.match(folder_name)
    if match:
        fit_type = match.group(1)
        target_type = match.group(2)
        valid_fit = ["noop", "fit", "strict"]
        valid_target = ["default", "targeted"]
        if fit_type in valid_fit and target_type in valid_target:
            return f"{fit_type}_{target_type}"
    return None

def main():
    # Pre-define expected_configs (fix undefined variable issue in global print)
    expected_configs = [
        "noop_default", "noop_targeted",
        "fit_default", "fit_targeted",
        "strict_default", "strict_targeted"
    ]
    
    # Iterate all target root directories
    for root_dir in TARGET_DIRS:
        if not os.path.isdir(root_dir):
            print(f"Warning: Root directory {root_dir} does not exist, skipping")
            continue
        
        # Reset temporary statistics for current root directory (avoid cross-directory contamination)
        current_root_err_total = 0
        
        # Iterate subfolders under root directory
        for sub_folder in os.listdir(root_dir):
            sub_folder_path = os.path.join(root_dir, sub_folder)
            if not (os.path.isdir(sub_folder_path) and sub_folder.endswith("_CSA_debug_10_0_5489")):
                continue
            
            # Extract configuration
            config_key = extract_config(sub_folder)
            if not config_key:
                continue  # Skip folders with unrecognized configuration
            
            # Check if current subfolder has .err files
            has_err = has_err_file(sub_folder_path)
            
            # Get start/end time
            info_file = os.path.join(sub_folder_path, "info")
            start_time = get_start_time(info_file)
            end_time = get_end_time(sub_folder_path)
            
            # Calculate time elapsed (core logic modification)
            time_diff_minutes = None
            # 1. Prioritize calculation from start/end time in .err file
            if start_time and end_time:
                time_diff = end_time - start_time
                time_diff_minutes = timedelta_to_minutes(time_diff)
            else:
                # 2. No .err file, extract Elapsed time from info file
                elapsed_minutes = get_elapsed_time_from_info(info_file)
                if elapsed_minutes is not None:
                    time_diff_minutes = elapsed_minutes
                else:
                    # 3. Fallback: default to 60 minutes
                    time_diff_minutes = 60.0
            
            # Update root directory statistics
            root_dir_stats[root_dir][config_key][0] += time_diff_minutes  # Total elapsed time
            root_dir_stats[root_dir][config_key][1] += 1                # Total folder count
            if has_err:
                root_dir_stats[root_dir][config_key][2] += 1            # Folder count with .err files
                current_root_err_total += 1  # Accumulate total err folders in current root directory
            
            # Update global statistics (update only if current root directory has err files finally, to be optimized)
            # Temporarily store first, update global after judging if root directory has err files
        
        # Core judgment: Skip output and global statistics update if total err folders in current root directory is 0
        if current_root_err_total == 0:
            print(f"\nSkip root directory {root_dir}: No .err files found in any subfolder")
            # Clear statistics for this directory (avoid empty data interference)
            root_dir_stats.pop(root_dir, None)
            continue
        
        # Update global statistics and output directory info only if root directory has err files
        # 1. Supplement global statistics update
        for config in expected_configs:
            if config in root_dir_stats[root_dir]:
                total_min, count, err_count = root_dir_stats[root_dir][config]
                global_stats[config][0] += total_min
                global_stats[config][1] += count
                global_stats[config][2] += err_count
        
        # 2. Output current root directory info and statistics
        print(f"\n{'='*80}")
        print(f"Processing root directory: {root_dir} (Total err folders: {current_root_err_total})")
        print(f"{'='*80}")
        
        # Print statistics for 6 configurations in current root directory
        print(f"\nStatistics for [{root_dir}]:")
        # Adjust header, add err file folder count field
        print(f"  Config: {'Config':<15} | Folder count: {'Total':>3} | Err folder count: {'Err':>3} | Total time: {'Time':>8} | Avg time: {'Avg':>6}")
        print(f"  {'-'*80}")
        for config in expected_configs:
            total_min, count, err_count = root_dir_stats[root_dir].get(config, [0.0, 0, 0])
            avg_min = round(total_min / count, 2) if count > 0 else 0.0
            # Add output of Err folder count column
            print(f"  Config: {config:<15} | Folder count: {count:>3} | Err folder count: {err_count:>3} | Total time: {total_min:>8.2f} mins | Avg time: {avg_min:>6.2f} mins")
    
    # Print global summary statistics
    print(f"\n{'='*80}")
    print(f"Global Summary Statistics (Only root dirs with .err files):")
    print(f"{'='*80}")
    # Add Err folder count column to global statistics
    print(f"  Config: {'Config':<15} | Folder count: {'Total':>3} | Err folder count: {'Err':>3} | Total time: {'Time':>8} | Avg time: {'Avg':>6}")
    print(f"  {'-'*80}")
    for config in expected_configs:
        total_min, count, err_count = global_stats[config]
        avg_min = round(total_min / count, 2) if count > 0 else 0.0
        print(f"  Config: {config:<15} | Folder count: {count:>3} | Err folder count: {err_count:>3} | Total time: {total_min:>8.2f} mins | Avg time: {avg_min:>6.2f} mins")

if __name__ == "__main__":
    main()