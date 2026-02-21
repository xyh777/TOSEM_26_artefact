import os
import re
from datetime import datetime
import openpyxl  # 用于处理xlsx文件

# -------------------------- Configuration Parameters --------------------------
root_dir = '/home/xyh/Desktop/Combine-SA-SE/experiment_results/klee_out' ##injected_bugs_benchmarks_results.zip
output_xlsx = '/home/xyh/Desktop/Combine-SA-SE/experiment_results/results_all_seeds_1_14.xlsx'

seeds = [5489, 1248143, 7370004, 8994709, 16344363]
modes = ['noop', 'fit', 'strict']
types = ['default', 'targeted']

TIME_FORMAT = '%Y-%m-%d %H:%M:%S'
MAX_ERROR_LINES = 10

# -------------------------- Build Column Names --------------------------
xlsx_columns = ['Index']
suffix_to_columns = {}

for seed in seeds:
    for mode in modes:
        for type_ in types:
            suffix = f'_{mode}_{type_}_CSA_debug_10_0_{seed}'
            error_col = f'{mode}_{type_}_ERROR_{seed}'
            elapsed_col = f'{mode}_{type_}_Elapsed_{seed}'
            duration_col = f'{mode}_{type_}_Duration_{seed}'
            xlsx_columns.append(error_col)
            xlsx_columns.append(elapsed_col)
            xlsx_columns.append(duration_col)
            suffix_to_columns[suffix] = (error_col, elapsed_col, duration_col)

# -------------------------- Core Utility Functions --------------------------
def has_err_files(folder_path):
    """
    Check if .ptr.err or .free.err files exist in the folder
    Return: True if exists, False otherwise
    """
    for file_name in os.listdir(folder_path):
        if file_name.endswith('.ptr.err') or file_name.endswith('.free.err'):
            return True
    return False

def get_terminate_time_from_err_files(folder_path):
    """Extract termination time from err files"""
    for file_name in os.listdir(folder_path):
        if not (file_name.endswith('.ptr.err') or file_name.endswith('.free.err')):
            continue
        
        file_path = os.path.join(folder_path, file_name)
        try:
            with open(file_path, 'r', encoding='utf-8', errors='ignore') as f:
                for line in f:
                    line_strip = line.strip()
                    if line_strip.startswith('terminateStateOnError Time:'):
                        terminate_time = line_strip.replace('terminateStateOnError Time:', '').strip()
                        if terminate_time:
                            return terminate_time
        except Exception as e:
            print(f"⚠️ Failed to read .err file: file={file_path}, error={str(e)}")
            continue
    return ''

def calculate_time_diff(start_time_str, end_time_str):
    """Calculate time difference between start/end time"""
    try:
        start_dt = datetime.strptime(start_time_str, TIME_FORMAT)
        end_dt = datetime.strptime(end_time_str, TIME_FORMAT)
        return round((end_dt - start_dt).total_seconds(), 2)
    except Exception as e:
        print(f"⚠️ Time parsing failed: start={start_time_str}, end={end_time_str}, error={str(e)}")
        return ''

def parse_elapsed_time(elapsed_str):
    """
    Specialized parsing for Elapsed: HH:MM:SS format string
    Input example: "Elapsed: 02:00:08" or "Elapsed time: 02:00:08"
    Output: Total seconds (e.g., 7208.0)
    """
    if not elapsed_str:
        return ''
    
    # Extract pure time part (only numbers and colons)
    time_part = re.search(r'(\d{1,2}:\d{2}:\d{2})', elapsed_str)
    if not time_part:
        print(f"⚠️ Cannot extract time part: {elapsed_str}")
        return ''
    
    # Split hours, minutes, seconds
    hms = time_part.group(1).split(':')
    if len(hms) != 3:
        print(f"⚠️ Invalid time format (not HH:MM:SS): {time_part.group(1)}")
        return ''
    
    try:
        hours = int(hms[0])
        minutes = int(hms[1])
        seconds = int(hms[2])
        total_seconds = hours * 3600 + minutes * 60 + seconds
        return round(total_seconds, 2)
    except ValueError as e:
        print(f"⚠️ Failed to convert to numbers: {time_part.group(1)}, error={e}")
        return ''

# -------------------------- Initialize Data --------------------------
data_dict = {}

# -------------------------- Traverse and Process Folders --------------------------
for folder_name in os.listdir(root_dir):
    folder_path = os.path.join(root_dir, folder_name)
    if not os.path.isdir(folder_path):
        continue
    
    matched = False
    for suffix, (error_key, elapsed_key, duration_key) in suffix_to_columns.items():
        if folder_name.endswith(suffix):
            # Initialize data for current index
            index = folder_name.replace(suffix, '')
            if index not in data_dict:
                data_dict[index] = {col: '' for col in xlsx_columns}
                data_dict[index]['Index'] = index
            
            # 1. Read ERROR information (only first 10 lines)
            message_file = os.path.join(folder_path, 'messages.txt')
            if os.path.isfile(message_file):
                error_content = []
                with open(message_file, 'r', encoding='utf-8', errors='ignore') as f:
                    for line in f:
                        line = line.strip()
                        if 'ERROR' in line and 'klee_assume' not in line:
                            error_content.append(line)
                            if len(error_content) >= MAX_ERROR_LINES:
                                break
                data_dict[index][error_key] = '\n'.join(error_content) if error_content else ''
            
            # 2. Read key information from info file
            start_time_str = ''
            elapsed_str = ''
            info_file = os.path.join(folder_path, 'info')
            if os.path.isfile(info_file):
                with open(info_file, 'r', encoding='utf-8', errors='ignore') as f:
                    for line in f:
                        line_strip = line.strip()
                        if line_strip.startswith('Started: '):
                            start_time_str = line_strip.replace('Started: ', '').strip()
                        if line_strip.startswith('Elapsed:'):  # Match all lines starting with Elapsed
                            elapsed_str = line_strip
                            data_dict[index][elapsed_key] = line_strip  # Save original line
            
            # 3. Core logic: Determine time calculation method based on err files existence
            duration = ''
            if has_err_files(folder_path):
                # Has err files: calculate using start/end time
                end_time_str = get_terminate_time_from_err_files(folder_path)
                if start_time_str and end_time_str:
                    duration = calculate_time_diff(start_time_str, end_time_str)
                else:
                    print(f"⚠️ Index {index}: Has err files but incomplete time info (start={start_time_str}, end={end_time_str})")
            else:
                # No err files: parse Elapsed time directly
                if elapsed_str:
                    print(elapsed_str)
                    duration = parse_elapsed_time(elapsed_str)
                    print(duration)
                    print(f"ℹ️ Index {index}: No err files, parsed Elapsed -> {elapsed_str} = {duration} seconds")
                else:
                    print(f"⚠️ Index {index}: No err files and no Elapsed information")
            
            # 4. Write duration
            data_dict[index][duration_key] = duration
            matched = True
            break
    
    # if not matched and folder_name != '.DS_Store':
    #     print(f"Warning: Unmatched folder name -> {folder_name}")

# -------------------------- Write to XLSX --------------------------
try:
    # Create a new workbook and active worksheet
    wb = openpyxl.Workbook()
    ws = wb.active
    ws.title = "Experiment Results"
    
    # Write header row
    ws.append(xlsx_columns)
    
    # Write data rows (sorted by Index)
    for row_data in sorted(data_dict.values(), key=lambda x: x['Index']):
        # Convert dict values to list in column order
        row = [row_data[col] for col in xlsx_columns]
        ws.append(row)
    
    # Save the workbook
    wb.save(output_xlsx)
    
    print(f"✅ Data successfully written to: {output_xlsx}")
    print(f"📊 Processed {len(data_dict)} indexes in total, XLSX file contains {len(xlsx_columns)} columns")
except Exception as e:
    print(f"❌ Failed to write XLSX file: {str(e)}")