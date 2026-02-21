import os
import fnmatch
import sys

# Force set stdout encoding to UTF-8 (resolve non-ASCII character encoding issues)
def setup_console_encoding():
    if sys.stdout.encoding != 'utf-8':
        try:
            # Special handling for Windows systems
            if sys.platform == 'win32':
                import ctypes
                kernel32 = ctypes.windll.kernel32
                kernel32.SetConsoleOutputCP(65001)  # UTF-8 code page
            # Reset stdout encoding
            sys.stdout.reconfigure(encoding='utf-8')
        except Exception:
            # Compatibility with older Python versions
            import io
            sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding='utf-8')

# Initialize encoding settings
setup_console_encoding()

# Define list of target main directories to traverse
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
    "openssl-simplified",
    "systemc",
    "combinations",
    "hardness-nfm22"
]

# Subdirectory suffix (matching rule remains unchanged, still ends with this)
SUBDIR_SUFFIX = "_CSA_debug_10_0_5489"

# Error file suffixes to match
ERROR_FILE_PATTERNS = ["*.ptr.err", "*.free.err"]

def has_error_file(dir_path):
    """Check if any error file exists in the specified directory, return True if found"""
    dir_path = os.path.normpath(dir_path)
    if not os.path.isdir(dir_path):
        return False
    
    try:
        for file_name in os.listdir(dir_path):
            file_path = os.path.join(dir_path, file_name)
            if os.path.isfile(file_path):
                for pattern in ERROR_FILE_PATTERNS:
                    if fnmatch.fnmatch(file_name, pattern):
                        return True
    except UnicodeDecodeError:
        print(f"⚠️  Directory {dir_path} contains filenames that cannot be decoded, skipping check")
        return False
    return False

def find_target_subdirs(main_dir):
    """Recursively find all subdirectories ending with the specified suffix under the main directory (matching rule unchanged)"""
    target_subdirs = []
    main_dir = os.path.normpath(main_dir)
    if not os.path.isdir(main_dir):
        return target_subdirs
    
    try:
        for root, dirs, files in os.walk(main_dir):
            for dir_name in dirs:
                if dir_name.endswith(SUBDIR_SUFFIX):
                    subdir_path = os.path.join(root, dir_name)
                    target_subdirs.append(subdir_path)
    except UnicodeDecodeError:
        print(f"⚠️  Main directory {main_dir} contains subdirectory names that cannot be decoded, skipping traversal")
    return target_subdirs

def main():
    count_results = {}
    for main_dir in TARGET_DIRS:
        print(f"\n===== Scanning main directory: {main_dir} =====")
        valid_unique_prefixes = set()  # Sets naturally remove duplicates

        if not os.path.isdir(main_dir):
            print(f"❌ Warning: Main directory {main_dir} does not exist, skipping statistics")
            count_results[main_dir] = 0
            continue

        target_subdirs = find_target_subdirs(main_dir)
        if not target_subdirs:
            print(f"⚠️  No subdirectories ending with {SUBDIR_SUFFIX} found")
            count_results[main_dir] = 0
            continue

        # Traverse target subdirectories, core logic to extract unique prefixes
        for subdir in target_subdirs:
            subdir_name = os.path.basename(subdir)
            # 【Core precise extraction: two-step cropping】
            # Step 1: Remove fixed suffix _CSA_debug_10_0_5489
            without_suffix = subdir_name.split(SUBDIR_SUFFIX)[0]
            # Step 2: Split by underscore, remove last two fields (e.g., fit, targeted), concatenate as unique prefix
            prefix_parts = without_suffix.split('_')
            if len(prefix_parts) >= 2:  # Only remove last two if there are at least 2 fields
                unique_prefix = '_'.join(prefix_parts[:-2])
            else:  # Fallback: if less than 2 fields, keep original string
                unique_prefix = without_suffix

            if has_error_file(subdir):
                valid_unique_prefixes.add(unique_prefix)
                # Print detailed info to verify if extraction result is correct
                print(f"✅ Original directory name: {subdir_name}")
                print(f"   After removing suffix: {without_suffix} | Final unique prefix: {unique_prefix}\n")

        # Save deduplicated count (length of set)
        count_results[main_dir] = len(valid_unique_prefixes)

    # Output final statistics
    print("\n=====================================")
    print("========== Final Statistics (Deduplicated) =============")
    print("=====================================\n")
    for main_dir, count in count_results.items():
        print(f"{main_dir}: {count}")

    total = sum(count_results.values())
    print(f"\nTotal number of deduplicated unique prefixes containing error files: {total}")

if __name__ == "__main__":
    main()