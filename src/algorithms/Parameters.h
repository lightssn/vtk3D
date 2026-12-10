#pragma once
#include <array>
#include <limits>
//预处理参数
struct PreprocessingParameter {
    unsigned medianRadius = 1; //中值滤波半径
    double isotropicSpacing = 0; //目标各向同性 0表示不重采样
};
//分割参数
struct SegmentationParameter {
    float lower = 1150, upper = std::numeric_limits<float>::max(); //CT 骨阈值（HU ≥ 1150 大致是皮质骨）
    bool largestComponent = false; //不只保留最大连通块
    unsigned closingRadius = 0; //关闭闭运算
};
//配准参数
struct RegistrationParameter {
    unsigned iterations = 40; //最大迭代次数
    double learningRate = 1; //学习率
};
//重建参数
struct ReconstructionParameter {
    double isoValue = 0.5; //表面重建等值面阈值，用于01二值掩膜
};
//表面后处理参数
struct SurfaceProcessingParameter {
    int smoothingIterations = 15; //平滑迭代次数
    double reduction = 0; //网格简化比例 0不简化
    bool normals = true; //是否计算法向量
};
