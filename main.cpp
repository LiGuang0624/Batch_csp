#include <iostream>
#include <fstream>
#include <vector>
#include <chrono>
#include <ctime>
#include <algorithm>
#include <random>
#include <unordered_set>
#include <unordered_map>
#include <queue>
#include <map>
#include <cmath>
#include <cstring>
#include <cassert>
#include <string>

#include "Graph.h"
#include "CoreGroup.h"
#include "TreeIndex.h"
#include "SharingIndex.h"
using namespace std;

void printUsage(const char* programName) {
    cout << "Usage: " << programName << " [options]" << endl;
    cout << "Options:" << endl;
    cout << "  -d <index>    Dataset index to use (0-6)" << endl;
    cout << "  -e <number>   Experiment to run (1=all, 2=exp1, 3=exp2, 4=exp3, 5=exp4, 6=exp5)" << endl;
    cout << "  -s1 <value>   shift_1 value (default: 12)" << endl;
    cout << "  -s2 <value>   shift_2 value (default: 100)" << endl;
    cout << "  -h            Show this help message" << endl;
    cout << endl;
    cout << "Datasets:" << endl;
    cout << "  0: CA-AstroPh" << endl;
    cout << "  1: Email-Enron (default)" << endl;
    cout << "  2: com-amazon" << endl;
    cout << "  3: com-youtube" << endl;
    cout << "  4: WikiTalk" << endl;
    cout << "  5: example" << endl;
    cout << "  6: facebook_combined" << endl;
}

using namespace std;
int shift_1 = 0;
int shift_2 = 0;
std::unordered_set<int> beginnodes; // 初始的点集合

// 创建结果目录
bool createResultsDir(const string& datasetName) {
    string dirPath = "results/" + datasetName;
#ifdef _WIN32
    string cmd = "mkdir \"" + dirPath + "\" 2>nul";
#else
    string cmd = "mkdir -p \"" + dirPath + "\"";
#endif
    int ret = system(cmd.c_str());
    return ret == 0;
}
// 结果结构
struct QueryResult {
    double time = 0;
    int size = 0;
    double density = 0;
    double qbd = 0;
};

struct AlgorithmResults {
    vector<QueryResult> perQuery;
    double totalTime = 0;
};

// 全局变量
double simi = 0;
double time_greedy = 0, time_steiner = 0, time_simple = 0;
double time_cluster = 0, time_1 = 0, time_2 = 0, time_3 = 0, time_4 = 0, clu_1 = 0; // 添加 time_4
// 查询集（供旧函数使用）
query_group group;

// 查询偏置密度计算（优化版）
double computeQueryBiasedDensity(const Graph& community, const query_nodes& Q, const Graph& originalGraph) {
    if (community.n == 0) return 0.0;
    unordered_map<int, int> dist;
    queue<int> q;
    for (int v : Q) {
        dist[v] = 0;
        q.push(v);
    }
    while (!q.empty()) {
        int u = q.front(); q.pop();
        int d = dist[u];
        for (int v : originalGraph.getNeighbors(u)) {
            if (dist.find(v) == dist.end()) {
                dist[v] = d + 1;
                q.push(v);
            }
        }
    }
    double sum = 0.0;
    for (const auto& p : community.adj) {
        int u = p.first;
        if (Q.find(u) != Q.end()) sum += 1.0;
        else {
            auto it = dist.find(u);
            if (it != dist.end()) sum += 1.0 / (it->second + 1);
        }
    }
    return sum / community.n;
}

// 查询连通性检查
bool isConnectedQuery(const Graph& graph, const query_nodes& Q) {
    if (Q.empty()) return true;
    int start = *Q.begin();
    unordered_set<int> visited;
    queue<int> q;
    q.push(start);
    visited.insert(start);
    size_t count = 1;
    while (!q.empty()) {
        int u = q.front(); q.pop();
        for (int v : graph.getNeighbors(u)) {
            if (visited.find(v) == visited.end()) {
                visited.insert(v);
                if (Q.find(v) != Q.end()) {
                    ++count;
                    if (count == Q.size()) return true;
                }
                q.push(v);
            }
        }
    }
    return count == Q.size();
}

// 相似度计算
double qSimilarity(query_nodes& qA, query_nodes& qB, Graph& graph) {
    unordered_set<int> neighborsA, neighborsB;
    for (int v : qA) neighborsA.insert(graph.getNeighbors(v).begin(), graph.getNeighbors(v).end());
    for (int v : qB) neighborsB.insert(graph.getNeighbors(v).begin(), graph.getNeighbors(v).end());
    vector<int> sortedA(neighborsA.begin(), neighborsA.end()), sortedB(neighborsB.begin(), neighborsB.end());
    sort(sortedA.begin(), sortedA.end());
    sort(sortedB.begin(), sortedB.end());
    vector<int> inter;
    set_intersection(sortedA.begin(), sortedA.end(), sortedB.begin(), sortedB.end(), back_inserter(inter));
    unordered_set<int> unionSet;
    unionSet.insert(neighborsA.begin(), neighborsA.end());
    unionSet.insert(neighborsB.begin(), neighborsB.end());
    if (unionSet.empty()) return 0;
    return (double)inter.size() / unionSet.size();
}

double groupSimilarity(const query_group& groupA, const query_group& groupB, Graph& graph) {
    double total = 0;
    for (auto& qA : groupA)
        for (auto& qB : groupB) {
            double x = qSimilarity(const_cast<query_nodes&>(qA), const_cast<query_nodes&>(qB), graph);
            if (x == 0) return 0;
            total += x;
        }
    return total / (groupA.size() * groupB.size());
}
// 生成连通查询

// 洗牌算法
void fisherYatesShuffle(std::vector<int>& vec) {
    // 使用当前时间作为随机数种子
    std::srand(static_cast<unsigned>(std::time(0)));

    for (int i = vec.size() - 1; i >= 0; --i) {
        // 生成一个0到i之间的随机索引
        int j = std::rand() % (i+1);
        // 交换vec[i]和vec[j]
        std::swap(vec[i], vec[j]);
    }
}
// 计算两个查询顶点集组之间的相似度, 1 - 邻居
double gSimilarity(query_group& groupA, query_group& groupB, Graph& graph) {
    double totalSimilarity = 0.0;
    for (query_nodes& qA : groupA) {
        for (query_nodes& qB : groupB) {
            double x = qSimilarity(qA, qB, graph);
            if (x == 0) { return 0; }
            totalSimilarity += x;
        }
    }
    return totalSimilarity / (groupA.size() * groupB.size());
}
void test_h0(Graph& graph) {
    beginnodes.clear();
    // 获取图中所有节点
    TreeIndex index = TreeIndex(graph);
    std::vector<int> allNodes;
    for (const auto& pair : index.getAdj()) {
        allNodes.push_back(pair.first);
    }

    std::unordered_set<int> visited; // 已包含过的点集合

    // 初始化随机数生成器
    srand(static_cast<unsigned int>(time(0)));
    // 打乱allNodes中元素的顺序
    fisherYatesShuffle(allNodes);

    // 获取所有点的核心度
    std::unordered_map<int, int> cores = CoreGroup::coreGroupsAlgorithm(index);

    // 随机取点，随机性太大 可改进
    for (auto& node : allNodes) {
        if (beginnodes.size() >= 10) {
            break;
        }

        if (cores[node] >= shift_1 && cores[node] <= shift_2 && visited.find(node) == visited.end()) {
            beginnodes.insert(node);
            visited.insert(node);

            int currentLevel = 0;  // 当前层数
            int maxLevel = 3;
            std::queue<int> qq;
            qq.push(node);
            while (!qq.empty() && currentLevel < maxLevel) {
                int levelSize = qq.size();  // 当前层的节点数量

                // 处理当前层的所有节点
                for (int i = 0; i < levelSize; i++) {
                    int current = qq.front();
                    qq.pop();

                    // 遍历所有邻居
                    for (int neighbor : graph.getNeighbors(current)) {
                        if (visited.find(neighbor) == visited.end()) {
                            qq.push(neighbor);
                            visited.insert(neighbor);
                        }
                    }
                }
                currentLevel++;  // 进入下一层
            }
        }
    }
    for (auto& node : beginnodes) {
        std::cout << node << " ";
        std::cout << cores[node] << std::endl;
    }

    std::cout << std::endl;
}
query_group generateGroupBySize(Graph& graph, double para, size_t a1, size_t a2, size_t a3) {
    group.clear();
    test_h0(graph);
    TreeIndex index = TreeIndex(graph);
    std::vector<int> allNodes;
    for (const auto& pair : index.getAdj()) {
        allNodes.push_back(pair.first);
    }
    std::unordered_map<int, int> cores = CoreGroup::coreGroupsAlgorithm(index); // 获取所有点的核心度

    int num = 100; // 随机测试100次
    std::unordered_set<int> visited2;
    for (int i = 0; i < num; i++) {

        if (i % 20 == 0) {
            visited2.clear();
        }

        std::unordered_set<int> querySet;
        std::vector<int> beginnodes_(beginnodes.begin(), beginnodes.end());
        fisherYatesShuffle(beginnodes_);
        for (auto& node : beginnodes_) {
            if (querySet.size() == a1) {
                break;
            }
            querySet.insert(node);
        }

        // 第1种取法
        for (auto& node : beginnodes_) {
            if (querySet.find(node) != querySet.end()) {
                continue;
            }
            if (querySet.size() == a2) {
                break;
            }
            int numQueryNodes = 1;
            for (auto& neighbor : graph.getNeighbors(node)) {
                if (numQueryNodes == 0) {
                    break;
                }
                if (visited2.find(neighbor) == visited2.end() && querySet.find(neighbor) == querySet.end() && beginnodes.find(neighbor) == beginnodes.end() && cores[neighbor] >= shift_1 && cores[neighbor] <= shift_2) {
                    querySet.insert(neighbor);
                    visited2.insert(neighbor);
                    numQueryNodes--;
                }
            }
        }

        // 第2种取法
        fisherYatesShuffle(allNodes);
        for (auto& node : allNodes) {
            if (querySet.size() >= a3) {
                break;
            }
            if (visited2.find(node) == visited2.end() && cores[node] >= shift_1 && cores[node] <= shift_2) {
                querySet.insert(node);
            }
        }
        group.push_back(querySet);
    }

    // 计算相似度
    simi = gSimilarity(group, group, graph);
    std::cout << "相似度为: " << simi << std::endl;
    simi = simi + para;
    return group;
}
query_group generateGroupBySimilarity(Graph& graph, double para, size_t a1, size_t a2, size_t a3) {
    group.clear();
    test_h0(graph);
    TreeIndex index = TreeIndex(graph);
    std::vector<int> allNodes;
    for (const auto& pair : index.getAdj()) {
        allNodes.push_back(pair.first);
    }
    std::unordered_map<int, int> cores = CoreGroup::coreGroupsAlgorithm(index); // 获取所有点的核心度

    int num = 20; // 随机测试100次
    std::unordered_set<int> visited2;
    for (int i = 0; i < num; i++) {

        if (i % 20 == 0) {
            visited2.clear();
        }

        std::unordered_set<int> querySet;
        std::vector<int> beginnodes_(beginnodes.begin(), beginnodes.end());
        fisherYatesShuffle(beginnodes_);
        if (group.empty()) {
            for (auto& node : beginnodes_) {
            if (querySet.size() == a1) break;
            querySet.insert(node);
            }
        }
        else {
            for(auto &node:group[0]){
                if(querySet.size()==a1)break;
                querySet.insert(node);
            }
        }

        // 第1种取法
        for (auto& node : beginnodes_) {
            if (querySet.find(node) != querySet.end()) {
                continue;
            }
            if (querySet.size() == a2) {
                break;
            }
            int numQueryNodes = 1;
            for (auto& neighbor : graph.getNeighbors(node)) {
                if (numQueryNodes == 0) {
                    break;
                }
                if (visited2.find(neighbor) == visited2.end() && querySet.find(neighbor) == querySet.end() && beginnodes.find(neighbor) == beginnodes.end() && cores[neighbor] >= shift_1 && cores[neighbor] <= shift_2) {
                    querySet.insert(neighbor);
                    visited2.insert(neighbor);
                    numQueryNodes--;
                }
            }
        }

        // 第2种取法
        fisherYatesShuffle(allNodes);
        for (auto& node : allNodes) {
            if (querySet.size() >= a3) {
                break;
            }
            if (visited2.find(node) == visited2.end() && cores[node] >= shift_1 && cores[node] <= shift_2) {
                querySet.insert(node);
            }
        }
        group.push_back(querySet);
    }

    // 计算相似度
    double simis = gSimilarity(group, group, graph);
    std::cout << "相似度为: " << simis << std::endl;

    return group;
}

// GS
AlgorithmResults runGS(Graph& graph, const query_group& group) {
    AlgorithmResults res;
    res.perQuery.resize(group.size());

    // 如果图的大小 > 5000，则跳过
    if (graph.n > 5000) {
        cout << "Skip GS: graph size " << graph.n << " > 5000" << endl;
        return res;
    }
    clock_t start = clock();
    for (size_t i = 0; i < group.size(); ++i) {
        clock_t qStart = clock();
        Graph ans = graph.globalsearch(const_cast<query_nodes&>(group[i]));
        clock_t qEnd = clock();
        res.perQuery[i].time = (double)(qEnd - qStart) / CLOCKS_PER_SEC;
        res.perQuery[i].size = ans.n;
        res.perQuery[i].density = (ans.n <= 1) ? 0 : 2.0 * ans.m / (ans.n * (ans.n - 1));
        res.perQuery[i].qbd = computeQueryBiasedDensity(ans, group[i], graph);
    }
    clock_t end = clock();
    res.totalTime = (double)(end - start) / CLOCKS_PER_SEC;
    return res;
}

// K-GS
AlgorithmResults runKGS(Graph& graph, const query_group& group, const vector<int>& Ks) {
    AlgorithmResults res;
    res.perQuery.resize(group.size());
    clock_t start = clock();
    for (size_t i = 0; i < group.size(); ++i) {
        clock_t qStart = clock();
        Graph ans = graph.kGlobalsearch(const_cast<query_nodes&>(group[i]), Ks[i]);
        clock_t qEnd = clock();
        res.perQuery[i].time = (double)(qEnd - qStart) / CLOCKS_PER_SEC;
        res.perQuery[i].size = ans.n;
        res.perQuery[i].density = (ans.n <= 1) ? 0 : 2.0 * ans.m / (ans.n * (ans.n - 1));
        res.perQuery[i].qbd = computeQueryBiasedDensity(ans, group[i], graph);
    }
    clock_t end = clock();
    res.totalTime = (double)(end - start) / CLOCKS_PER_SEC;
    return res;
}

// Grcon
AlgorithmResults runGrcon(Graph& graph, const query_group& group) {
    AlgorithmResults res;
    res.perQuery.resize(group.size());
    TreeIndex index(graph);
    clock_t start = clock();
    for (size_t i = 0; i < group.size(); ++i) {
        clock_t qStart = clock();
        int k = 0;
        unordered_set<int> H = index.RetrievalShellStruct(const_cast<query_nodes&>(group[i]), k);
        cout<<"K值是："<<k<<endl;
        unordered_set<int> H_min = index.greedyConnection(const_cast<query_nodes&>(group[i]), k, H);
        clock_t qEnd = clock();
        res.perQuery[i].time = (double)(qEnd - qStart) / CLOCKS_PER_SEC;
        res.perQuery[i].size = H_min.size();
        Graph subgraph(H_min, graph);
        res.perQuery[i].density = (subgraph.n <= 1) ? 0 : 2.0 * subgraph.m / (subgraph.n * (subgraph.n - 1));
        res.perQuery[i].qbd = computeQueryBiasedDensity(subgraph, group[i], graph);
    }
    clock_t end = clock();
    res.totalTime = (double)(end - start) / CLOCKS_PER_SEC;
    return res;
}

// batch‑Grcon‑mergeSameSteiner
AlgorithmResults runBatchMerge(Graph& graph, const query_group& group) {
    AlgorithmResults res;
    res.perQuery.resize(group.size());
    TreeIndex index(graph);
    clock_t start = clock();

    // 为每个查询计算 H* 和 greedy 结果（仅 greedyStep）
    unordered_map<int, unordered_set<int>> Ha;
    unordered_map<int, int> Ks;
    for (size_t i = 0; i < group.size(); ++i) {
        int k;
        unordered_set<int> H = index.RetrievalShellStruct(const_cast<query_nodes&>(group[i]), k);
        unordered_set<int> H_greedy = index.greedy(const_cast<query_nodes&>(group[i]), k, H);
        Ha[i] = H_greedy;
        Ks[i] = k;
    }

    // 计算每个查询的 Steiner 树
    unordered_map<int, unordered_set<int>> q2;
    for (size_t i = 0; i < group.size(); ++i) {
        q2[i] = index.generate_steniorTree(Ha[i], const_cast<query_nodes&>(group[i]));
    }

    // 合并相同 Steiner 树的查询
    map<vector<int>, vector<int>> steinerToQueries;
    for (size_t i = 0; i < group.size(); ++i) {
        vector<int> key(q2[i].begin(), q2[i].end());
        sort(key.begin(), key.end());
        steinerToQueries[key].push_back(i);
    }

    // 对每个类执行 connectionStep
    for (auto& kv : steinerToQueries) {
        auto& ids = kv.second;
        int rep = ids[0];
        unordered_set<int> H_min = index.connectionStep(Ha[rep], const_cast<query_nodes&>(group[rep]), Ks[rep]);
        Graph subgraph(H_min, graph);
        double density = (subgraph.n <= 1) ? 0 : 2.0 * subgraph.m / (subgraph.n * (subgraph.n - 1));
        double qbd = computeQueryBiasedDensity(subgraph, group[rep], graph);
        for (int id : ids) {
            res.perQuery[id].size = H_min.size();
            res.perQuery[id].density = density;
            res.perQuery[id].qbd = qbd;
        }
    }

    clock_t end = clock();
    res.totalTime = (double)(end - start) / CLOCKS_PER_SEC;
    for (size_t i = 0; i < group.size(); ++i) res.perQuery[i].time = res.totalTime;
    return res;
}

// 辅助函数：按相似度聚类（返回查询索引的聚类）
vector<vector<int>> clusterBySimilarity(const Graph& graph, const query_group& group, double threshold) {
    int n = group.size();
    vector<vector<int>> clusters;
    for (int i = 0; i < n; ++i) clusters.push_back({i});
    if (n <= 1) return clusters;

    // 预处理：将后面的组与第一组合并
    for (size_t i = 1; i < n; ) {
        if (i >= clusters.size()) break;
        double sim = 0.0;
        for (int idxA : clusters[i]) {
            for (int idxB : clusters[0]) {
                double s = qSimilarity(const_cast<query_nodes&>(group[idxA]), const_cast<query_nodes&>(group[idxB]), const_cast<Graph&>(graph));
                if (s == 0) { sim = 0; break; }
                sim += s;
            }
            if (sim == 0) break;
        }
        if (!clusters[i].empty() && !clusters[0].empty())
            sim /= (clusters[i].size() * clusters[0].size());
        else sim = 0;
        if (sim >= threshold) {
            clusters[0].insert(clusters[0].end(), clusters[i].begin(), clusters[i].end());
            clusters.erase(clusters.begin() + i);
            n = clusters.size();
        } else {
            ++i;
        }
    }

    // 构建相似度矩阵和堆
    n = clusters.size();
    vector<vector<double>> simMat(n, vector<double>(n, -1.0));
    priority_queue<tuple<double, int, int>> heap;
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = i+1; j < n; ++j) {
            double total = 0.0;
            for (int idxA : clusters[i]) {
                for (int idxB : clusters[j]) {
                    double s = qSimilarity(const_cast<query_nodes&>(group[idxA]), const_cast<query_nodes&>(group[idxB]), const_cast<Graph&>(graph));
                    if (s == 0) { total = 0; break; }
                    total += s;
                }
                if (total == 0) break;
            }
            if (total > 0) total /= (clusters[i].size() * clusters[j].size());
            simMat[i][j] = simMat[j][i] = total;
            if (total >= threshold) heap.push({total, (int)i, (int)j});
        }
    }

    // 层次迭代合并
    while (clusters.size() > 1) {
        int bestI = -1, bestJ = -1;
        double bestSim = -1.0;
        while (!heap.empty()) {
            auto [sim, i, j] = heap.top(); heap.pop();
            if (i >= (int)clusters.size() || j >= (int)clusters.size()) continue;
            if (fabs(simMat[i][j] - sim) > 1e-9) continue;
            bestI = i; bestJ = j; bestSim = sim;
            break;
        }
        if (bestI == -1 || bestSim < threshold) break;

        // 合并
        clusters[bestI].insert(clusters[bestI].end(), clusters[bestJ].begin(), clusters[bestJ].end());
        size_t del = bestJ;
        clusters.erase(clusters.begin() + del);

        // 更新相似度矩阵
        size_t newSize = clusters.size();
        vector<vector<double>> newMat(newSize, vector<double>(newSize, -1.0));
        for (size_t i = 0; i < newSize; ++i) {
            size_t oldI = (i < del) ? i : i+1;
            for (size_t j = i+1; j < newSize; ++j) {
                size_t oldJ = (j < del) ? j : j+1;
                if (oldI < simMat.size() && oldJ < simMat.size())
                    newMat[i][j] = simMat[oldI][oldJ];
            }
        }
        for (size_t i = 0; i < newSize; ++i) {
            if (i == bestI) continue;
            double total = 0.0;
            for (int idxA : clusters[i]) {
                for (int idxB : clusters[bestI]) {
                    double s = qSimilarity(const_cast<query_nodes&>(group[idxA]), const_cast<query_nodes&>(group[idxB]), const_cast<Graph&>(graph));
                    if (s == 0) { total = 0; break; }
                    total += s;
                }
                if (total == 0) break;
            }
            if (total > 0) total /= (clusters[i].size() * clusters[bestI].size());
            newMat[i][bestI] = newMat[bestI][i] = total;
        }
        simMat = move(newMat);

        // 重建堆
        heap = priority_queue<tuple<double,int,int>>();
        for (size_t i = 0; i < newSize; ++i) {
            for (size_t j = i+1; j < newSize; ++j) {
                if (simMat[i][j] >= threshold) heap.push({simMat[i][j], (int)i, (int)j});
            }
        }
    }
    return clusters;
}
// batch‑Grcon‑final（使用三步优化）
AlgorithmResults runBatchFinal(Graph& graph, const query_group& group) {
    AlgorithmResults res;
    res.perQuery.resize(group.size());
    clock_t start = clock();

    // 1. 相似度聚类
    auto clusters = clusterBySimilarity(graph, group, simi);

    // 2. 计算每个聚类的父节点，并合并相同父节点的聚类
    SharingIndex index(graph);
    unordered_map<int, vector<int>> parentToClusters;
    for (size_t i = 0; i < clusters.size(); ++i) {
        query_nodes mergedQ;
        for (int idx : clusters[i]) mergedQ.insert(group[idx].begin(), group[idx].end());
        int father = index.find_father(mergedQ);
        parentToClusters[father].push_back(i);
    }

    vector<vector<int>> finalClusters;
    for (auto& p : parentToClusters) {
        vector<int> merged;
        for (int ci : p.second) merged.insert(merged.end(), clusters[ci].begin(), clusters[ci].end());
        finalClusters.push_back(merged);
    }

    // 3. 对每个最终聚类执行优化流程
    unordered_map<int, unordered_set<int>> resultsMap;
    for (const auto& clusterIndices : finalClusters) {
        // 合并查询顶点
        query_nodes mergedQ;
        for (int idx : clusterIndices) mergedQ.insert(group[idx].begin(), group[idx].end());

        // 获取 H* 和 k
        int k = 0;
        unordered_set<int> H = index.RetrievalShellStruct(const_cast<query_nodes&>(mergedQ), k);

        // greedyStep
        unordered_set<int> H_greedy = index.greedyStep(mergedQ, k, H);

        // 4. 为每个查询计算 Steiner 树
        unordered_map<int, unordered_set<int>> steinerTrees;
        for (int idx : clusterIndices) {
            steinerTrees[idx] = index.steinerTree(H_greedy, const_cast<query_nodes&>(group[idx]));
        }

        // 在 4 和 5 之间：使用 SharingIndex 中已有的 Clustering_first
        index.threshold = static_cast<int>(group.size());
        for (size_t i = 0; i < group.size(); ++i) {
            index.codetoid[static_cast<int>(i)] = -1000000000 - static_cast<int>(i);
        }
        unordered_set<int> ids;
        for (int idx : clusterIndices) {
            query_nodes singleQ = group[idx];
            int father = index.find_father(singleQ);
            index.codetoid[idx] = father;
            ids.insert(idx);
        }
        index.Clustering_first(ids);

        // 5. 在 Clustering_first 的每个子簇内，合并相同 Steiner 树
        for (const auto& pair : index.clusters) {
            const auto& firstCluster = pair.second;
            map<vector<int>, vector<int>> steinerToQueries;
            for (int idx : firstCluster) {
                vector<int> key(steinerTrees[idx].begin(), steinerTrees[idx].end());
                sort(key.begin(), key.end());
                steinerToQueries[key].push_back(idx);
            }

            // 对每组执行 connectionStep，结果共享
            for (auto& kv : steinerToQueries) {
                const auto& indices = kv.second;
                int rep = indices[0];
                unordered_set<int> H_min = index.connectionStep(H_greedy, const_cast<query_nodes&>(group[rep]), k);
                for (int idx : indices) resultsMap[idx] = H_min;
            }
        }
    }

    // 将结果填入 AlgorithmResults
    for (size_t i = 0; i < group.size(); ++i) {
        unordered_set<int> H_min = resultsMap[i];
        res.perQuery[i].size = H_min.size();
        Graph subgraph(H_min, graph);
        res.perQuery[i].density = (subgraph.n <= 1) ? 0 : 2.0 * subgraph.m / (subgraph.n * (subgraph.n - 1));
        res.perQuery[i].qbd = computeQueryBiasedDensity(subgraph, group[i], graph);
    }

    clock_t end = clock();
    res.totalTime = (double)(end - start) / CLOCKS_PER_SEC;
    for (size_t i = 0; i < group.size(); ++i) res.perQuery[i].time = res.totalTime;
    return res;
}


void experiment1(Graph& graph, const string& datasetName) {
    vector<double> sims = {0.2, 0.4, 0.6, 0.8};
    int groupSize = 20;
    int querySize = 10;
    simi = 0.5; //默认阈值是0.5
    string outputPath = "results/" + datasetName + "/experiment1.csv";
    ofstream out(outputPath);
    out << "dataset,similarity,algorithm,avg_time,avg_size,avg_density,avg_qbd" << endl;

    for (double sim : sims) {
        int num=0;
        if(sim==0.2){num=2;}
        if(sim==0.4){num=4;}
        if(sim==0.6){num=6;}
        if(sim==0.8){num=8;}
        //100个查询，每个查询大小固定是10
        auto group = generateGroupBySimilarity(graph, -0.7, num, 8, 10);
        sim=gSimilarity(group, group, graph);
        cout<<"GS:"<<endl;
        auto gsRes = runGS(graph, group);

        cout<<"runGrcon:"<<endl;
        auto grconRes = runGrcon(graph, group);

        vector<int> Ks;
        for (auto& qr : grconRes.perQuery) Ks.push_back(qr.size);
        cout<<"runKGS:"<<endl;
        auto kgsRes = runKGS(graph, group, Ks);

        cout<<"runBatchMerge:"<<endl;
        auto mergeRes = runBatchMerge(graph, group);

        cout<<"runBatchFinal:"<<endl;
        auto finalRes = runBatchFinal(graph, group);

        auto writeRow = [&](const string& algo, const AlgorithmResults& res) {
            double avgTime = res.totalTime / groupSize;
            double avgSize = 0, avgDensity = 0, avgQbd = 0;
            for (const auto& qr : res.perQuery) {
                avgSize += qr.size;
                avgDensity += qr.density;
                avgQbd += qr.qbd;
            }
            avgSize /= groupSize;
            avgDensity /= groupSize;
            avgQbd /= groupSize;
            out << datasetName << "," << sim << "," << algo << ","
                << avgTime << "," << avgSize << "," << avgDensity << "," << avgQbd << endl;
        };

        writeRow("GS", gsRes);
        writeRow("K-GS", kgsRes);
        writeRow("Grcon", grconRes);
        writeRow("batch-merge", mergeRes);
        writeRow("batch-final", finalRes);
    }
    out.close();
}
void experiment2(Graph& graph, const string& datasetName) {
    vector<int> qSizes = {2,4,8,16,32};
    int groupSize = 100;
    simi = 0.5;
    string outputPath = "results/" + datasetName + "/experiment2.csv";
    ofstream out(outputPath);
    out << "dataset,|Q|,algorithm,avg_time,avg_size,avg_density,avg_qbd" << endl;

    for (int qSize : qSizes) {
        //固定相似度0.5左右
        auto group = generateGroupBySize(graph,0,qSize/2,qSize-2,qSize);
        auto gsRes = runGS(graph, group);
        auto grconRes = runGrcon(graph, group);
        vector<int> Ks;
        for (auto& qr : grconRes.perQuery) Ks.push_back(qr.size);
        auto kgsRes = runKGS(graph, group, Ks);
        auto mergeRes = runBatchMerge(graph, group);
        auto finalRes = runBatchFinal(graph, group);

        auto writeRow = [&](const string& algo, const AlgorithmResults& res) {
            double avgTime = res.totalTime / groupSize;
            double avgSize = 0, avgDensity = 0, avgQbd = 0;
            for (const auto& qr : res.perQuery) {
                avgSize += qr.size;
                avgDensity += qr.density;
                avgQbd += qr.qbd;
            }
            avgSize /= groupSize;
            avgDensity /= groupSize;
            avgQbd /= groupSize;
            out << datasetName << "," << qSize << "," << algo << ","
                << avgTime << "," << avgSize << "," << avgDensity << "," << avgQbd << endl;
        };

        writeRow("GS", gsRes);
        writeRow("K-GS", kgsRes);
        writeRow("Grcon", grconRes);
        writeRow("batch-merge", mergeRes);
        writeRow("batch-final", finalRes);
    }
    out.close();
}
void experiment3(Graph& graph, const string& datasetName) {
    int groupSize = 10;
    int querySize = 10;
    auto group = generateGroupBySize(graph,0,4,8,10);
    // 重置全局计时变量
    time_1 = time_2 = time_3 = clu_1 = 0;

    // 直接调用 batch-final 算法内部计时
    // 为了获取各阶段时间，我们单独实现一个带计时的版本
    auto finalRes = runBatchFinal(graph, group);
    // 注意：runBatchFinal 内部并不使用 time_1, time_2, time_3，因此我们需要单独实现分解版本
    // 这里简单起见，我们假设 runBatchFinal 内部已经记录了时间（需要修改 runBatchFinal 来累加）
    // 或者我们单独写一个专门用于实验三的函数。

    // 由于 runBatchFinal 内部未记录 time_1 等，我们重新实现一个计时版本：
    // 以下是分解版本的实现（可替换 runBatchFinal 的调用）
    // 但为了保持简洁，我们直接在 experiment3 中实现：
    {
        // 1. 聚类时间
        clock_t clu_start = clock();
        auto clusters = clusterBySimilarity(graph, group, simi);
        clock_t clu_end = clock();
        double clustering_time = (double)(clu_end - clu_start) / CLOCKS_PER_SEC;

        // 2. 计算父节点并合并
        TreeIndex index(graph);
        unordered_map<int, vector<int>> parentToClusters;
        for (size_t i = 0; i < clusters.size(); ++i) {
            query_nodes mergedQ;
            for (int idx : clusters[i]) mergedQ.insert(group[idx].begin(), group[idx].end());
            int father = index.find_father(mergedQ);
            parentToClusters[father].push_back(i);
        }

        vector<vector<int>> finalClusters;
        for (auto& p : parentToClusters) {
            vector<int> merged;
            for (int ci : p.second) merged.insert(merged.end(), clusters[ci].begin(), clusters[ci].end());
            finalClusters.push_back(merged);
        }

        double greedy_time = 0, steiner_time = 0, simple_time = 0;

        for (const auto& clusterIndices : finalClusters) {
            query_nodes mergedQ;
            for (int idx : clusterIndices) mergedQ.insert(group[idx].begin(), group[idx].end());

            int k = 0;
            unordered_set<int> H = index.RetrievalShellStruct(const_cast<query_nodes&>(mergedQ), k);

            // 计时 greedyStep
            clock_t g_start = clock();
            unordered_set<int> H_greedy = index.greedyStep(mergedQ, k, H);
            clock_t g_end = clock();
            greedy_time += (double)(g_end - g_start) / CLOCKS_PER_SEC;

            // 计时 Steiner 树和 simple greedy（即 connectionStep）
            clock_t s_start = clock();
            unordered_set<int> H_min = index.connectionStep(H_greedy, mergedQ, k);
            clock_t s_end = clock();
            // connectionStep 内部包含 steinerTree 和 greedyStep_simply，无法细分，故合并为 steiner_time
            steiner_time += (double)(s_end - s_start) / CLOCKS_PER_SEC;
        }

        string outputPath = "results/" + datasetName + "/experiment3.csv";
        ofstream out(outputPath);
        out << "dataset,|Q|,clustering_time,greedy_time,steiner_time,simple_time" << endl;
        out << datasetName << "," << querySize << "," << clustering_time << "," << greedy_time << "," << steiner_time << ",0" << endl;
        out.close();
    }
}

void experiment4(Graph& graph, const string& datasetName) {
    vector<double> gammas = {0.0, 0.2, 0.4, 0.6, 0.8, 1.0};
    int groupSize = 100;
    int querySize = 10;
    string outputPath = "results/" + datasetName + "/experiment4.csv";
    ofstream out(outputPath);
    out << "dataset,γ,avg_time" << endl;

    auto group = generateGroupBySize(graph, 0,4,8,10); // 固定种子

    for (double gamma : gammas) {
        simi = gamma;
        clock_t start = clock();
        auto res = runBatchFinal(graph, group);
        clock_t end = clock();
        double totalTime = (double)(end - start) / CLOCKS_PER_SEC;
        out << datasetName << "," << gamma << "," << totalTime / groupSize << endl;
    }
    out.close();
}

void experiment5(const vector<string>& datasets, const vector<string>& datasetNames) {
    int groupSize = 100;
    int querySize = 8;
    string outputPath = "results/experiment5.csv";
    ofstream out(outputPath);
    out << "dataset,n,m,algorithm,avg_time" << endl;

    for (size_t d = 0; d < datasets.size(); ++d) {
        Graph graph("dataset/" + datasets[d]);
        auto group = generateGroupBySize(graph, 0,4,4,8);
        auto gsRes = runGS(graph, group);
        auto grconRes = runGrcon(graph, group);
        vector<int> Ks;
        for (auto& qr : grconRes.perQuery) Ks.push_back(qr.size);
        auto kgsRes = runKGS(graph, group, Ks);
        auto mergeRes = runBatchMerge(graph, group);
        auto finalRes = runBatchFinal(graph, group);

        out << datasetNames[d] << "," << graph.n << "," << graph.m << ",GS," << gsRes.totalTime/groupSize << endl;
        out << datasetNames[d] << "," << graph.n << "," << graph.m << ",K-GS," << kgsRes.totalTime/groupSize << endl;
        out << datasetNames[d] << "," << graph.n << "," << graph.m << ",Grcon," << grconRes.totalTime/groupSize << endl;
        out << datasetNames[d] << "," << graph.n << "," << graph.m << ",batch-merge," << mergeRes.totalTime/groupSize << endl;
        out << datasetNames[d] << "," << graph.n << "," << graph.m << ",batch-final," << finalRes.totalTime/groupSize << endl;
    }
    out.close();
}

int main(int argc, char* argv[]) {
    vector<string> datasets = {
        "CA-AstroPh.txt",
        "Email-Enron.txt",
        "com-amazon.txt",
        "com-youtube.ungraph.txt",
        "WikiTalk.txt",
        "example.txt",
        "facebook_combined.txt"
    };
    vector<string> datasetNames = {"CA-AstroPh", "Email", "Amazon", "Youtube", "WikiTalk", "example", "Facebook"};

    int datasetIndex = 1;  // 默认使用 Email-Enron
    int experiment = 1;     // 默认运行所有实验
    shift_1 = 12;
    shift_2 = 100;

    // 解析命令行参数
    for (int i = 1; i < argc; ++i) {
        string arg = argv[i];

        if (arg == "-h" || arg == "--help") {
            printUsage(argv[0]);
            return 0;
        }
        else if (arg == "-d" && i + 1 < argc) {
            datasetIndex = atoi(argv[++i]);
            if (datasetIndex < 0 || datasetIndex >= (int)datasets.size()) {
                cerr << "Error: Dataset index must be between 0 and " << datasets.size() - 1 << endl;
                return 1;
            }
        }
        else if (arg == "-e" && i + 1 < argc) {
            experiment = atoi(argv[++i]);
            if (experiment < 1 || experiment > 6) {
                cerr << "Error: Experiment must be between 1 and 6" << endl;
                return 1;
            }
        }
        else if (arg == "-s1" && i + 1 < argc) {
            shift_1 = atoi(argv[++i]);
        }
        else if (arg == "-s2" && i + 1 < argc) {
            shift_2 = atoi(argv[++i]);
        }
        else {
            cerr << "Unknown option: " << arg << endl;
            printUsage(argv[0]);
            return 1;
        }
    }

    cout << "Using dataset: " << datasetNames[datasetIndex] << " (" << datasets[datasetIndex] << ")" << endl;
    cout << "shift_1: " << shift_1 << ", shift_2: " << shift_2 << endl;

    // 创建结果目录
    if (!createResultsDir(datasetNames[datasetIndex])) {
        cerr << "Warning: Could not create results directory" << endl;
    }

    // 加载图数据
    Graph graph("dataset/" + datasets[datasetIndex]);

    // 根据实验参数运行相应的实验
    if (experiment == 1 || experiment == 2) {
        cout << "Running Experiment 1..." << endl;
        experiment1(graph, datasetNames[datasetIndex]);
    }
    if (experiment == 1 || experiment == 3) {
        cout << "Running Experiment 2..." << endl;
        experiment2(graph, datasetNames[datasetIndex]);
    }
    if (experiment == 1 || experiment == 4) {
        cout << "Running Experiment 3..." << endl;
        experiment3(graph, datasetNames[datasetIndex]);
    }
    if (experiment == 1 || experiment == 5) {
        cout << "Running Experiment 4..." << endl;
        experiment4(graph, datasetNames[datasetIndex]);
    }
    if (experiment == 1 || experiment == 6) {
        cout << "Running Experiment 5..." << endl;
        experiment5(datasets, datasetNames);
    }

    cout << "All experiments completed!" << endl;
    return 0;
}