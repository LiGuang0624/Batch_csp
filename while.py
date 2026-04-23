import subprocess
import sys
import os

def main():
    # 可执行文件路径（可修改为完整路径，例如 r"C:\Program Files\CSP\CSP.exe"）
    exe_path = "CSP.exe"
    times = 5  # 运行次数

    # 检查可执行文件是否存在
    if not os.path.isfile(exe_path):
        print(f"错误：找不到可执行文件 '{exe_path}'。请检查路径。")
        sys.exit(1)

    for i in range(1, times + 1):
        print(f"第 {i} 次启动 {exe_path}...")
        try:
            # 启动程序并等待结束
            result = subprocess.run([exe_path], check=False)
            print(f"第 {i} 次执行完成，返回码: {result.returncode}")
        except Exception as e:
            print(f"第 {i} 次执行时出现异常: {e}")

    print("所有 5 次执行完毕。")
433
if __name__ == "__main__":
    main()