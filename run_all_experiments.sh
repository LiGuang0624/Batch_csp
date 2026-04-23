#!/bin/bash

# 批量运行所有数据集的实验（强制每次编译）
# 用法: ./run_all_experiments.sh [program_name]

PROGRAM_NAME="${1:-./csp}"

# ---------- 强制重新编译 ---------- #
echo "强制重新编译程序..."

# 修复 TreeIndex.cpp 中的拼写错误
if [ -f TreeIndex.cpp ]; then
    echo "修复 TreeIndex.cpp 中的 td::priority_queue 拼写错误..."
    sed -i 's/\<td::priority_queue\>/std::priority_queue/g' TreeIndex.cpp
fi

# 尝试使用 Makefile
if [[ -f "Makefile" ]] || [[ -f "makefile" ]]; then
    echo "检测到 Makefile，执行 make clean && make ..."
    make clean
    make
    if [[ $? -eq 0 && -f "csp" ]]; then
        echo "make 编译成功！"
        PROGRAM_NAME="./csp"
    else
        echo "make 编译失败，请手动编译。"
        exit 1
    fi
else
    # 使用 g++ 编译所有 .cpp 文件，指定 C++17
    echo "未找到 Makefile，使用 g++ 编译所有 .cpp 文件 (C++17)..."
    g++ -std=c++17 -O3 -o csp *.cpp
    if [[ $? -eq 0 && -f "csp" ]]; then
        echo "g++ 编译成功！"
        PROGRAM_NAME="./csp"
    else
        echo "g++ 编译失败，请手动编译后再运行本脚本。"
        exit 1
    fi
fi

# ---------- 原有批量实验逻辑 ---------- #
DATASETS=("CA-AstroPh" "Email" "Amazon" "Youtube" "WikiTalk")
INDICES=(0 1 2 3 4)

# 为每个数据集创建结果目录
for dataset in "${DATASETS[@]}"; do
    mkdir -p "results/$dataset"
done

echo "开始运行批量实验..."
echo "程序: $PROGRAM_NAME"
echo "数据集: ${DATASETS[*]}"
echo ""

# 为每个数据集运行实验（后台进程）
for i in "${!DATASETS[@]}"; do
    dataset="${DATASETS[$i]}"
    index="${INDICES[$i]}"

    echo "启动数据集 $dataset (索引: $index) 的实验..."

    # 使用 nohup 在后台运行，输出到日志文件
    nohup "$PROGRAM_NAME" -d "$index" \
        > "results/$dataset/nohup.out" 2>&1 &

    # 保存进程ID
    echo $! > "results/$dataset/pid"

    echo "数据集 $dataset 已启动 (PID: $(cat results/$dataset/pid))"
    sleep 1  # 避免同时启动过多进程
done

echo ""
echo "所有实验已启动！"
echo "使用以下命令查看进度："
echo "  查看进程: ps aux | grep csp"
echo "  查看日志: cat results/DATASET_NAME/nohup.out"
echo ""
echo "等待所有实验完成..."
wait
echo "所有实验完成！"