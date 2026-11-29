
#include <opencv2/opencv.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#ifdef _WIN32
#  define NOMINMAX        // 防止 <windows.h> 的 min/max 宏破坏 std::min/std::max
#  include <windows.h>    // SetConsoleOutputCP：控制台显示中文
#endif

namespace {

bool fileExists(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return f.good();
}

// 依次在 images/、../images/、../../images/ 里找图片，从根目录或 build 目录运行都能读到
std::string findImage(const std::string& name) {
    const std::vector<std::string> dirs = {"images/", "../images/", "../../images/"};
    for (const auto& d : dirs) {
        const std::string p = d + name;
        if (fileExists(p)) return p;
    }
    return "images/" + name;
}

// 结果图统一存到项目根目录的 results/ 下
std::string makeOutPath(const std::string& inPath, const std::string& outName) {
    const std::filesystem::path dir =
        std::filesystem::path(inPath).parent_path().parent_path() / "results";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return (dir / outName).string();
}

// 任务一：HSV 颜色分割 -> 轮廓 -> 最小外接旋转矩形
cv::Mat task1(const std::string& inPath, const std::string& outPath) {
    cv::Mat src = cv::imread(inPath, cv::IMREAD_COLOR);
    if (src.empty()) {
        std::cerr << "[任务一] 读取失败: " << inPath << std::endl;
        return {};
    }
    std::printf("\n===== 任务一：蓝色 / 红色矩形区域 =====\n");
    std::printf("输入: %s  (%d x %d)\n", inPath.c_str(), src.cols, src.rows);

    cv::Mat hsv;
    cv::cvtColor(src, hsv, cv::COLOR_BGR2HSV);

    // 红色在色相环上跨 0 度，因此分 0~12 和 168~180 两段再合并
    cv::Mat blueMask, redLow, redHigh, redMask;
    cv::inRange(hsv, cv::Scalar(100, 110, 60), cv::Scalar(130, 255, 255), blueMask);
    cv::inRange(hsv, cv::Scalar(0, 110, 60), cv::Scalar(12, 255, 255), redLow);
    cv::inRange(hsv, cv::Scalar(168, 110, 60), cv::Scalar(180, 255, 255), redHigh);
    cv::bitwise_or(redLow, redHigh, redMask);

    // 开运算去掉零散噪点
    const cv::Mat kernel = cv::getStructuringElement(cv::MORPH_RECT, cv::Size(3, 3));
    cv::morphologyEx(blueMask, blueMask, cv::MORPH_OPEN, kernel);
    cv::morphologyEx(redMask, redMask, cv::MORPH_OPEN, kernel);

    cv::Mat out = src.clone();
    int nBlue = 0, nRed = 0;

    // 长条是斜的，必须用最小外接旋转矩形才贴合
    auto detect = [&](const cv::Mat& mask, const cv::Scalar& color, const char* tag, int& count) {
        std::vector<std::vector<cv::Point>> contours;
        cv::findContours(mask, contours, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_SIMPLE);

        for (const auto& c : contours) {
            const double area = cv::contourArea(c);
            if (area < 50.0) continue;              // 面积过小视为噪声

            const cv::RotatedRect r = cv::minAreaRect(c);
            cv::Point2f pts[4];
            r.points(pts);
            std::vector<cv::Point> poly;
            for (const auto& p : pts) poly.push_back(cv::Point(cvRound(p.x), cvRound(p.y)));
            cv::polylines(out, poly, true, color, 2, cv::LINE_AA);

            std::printf("   %s#%d  中心=(%6.1f,%6.1f)  边长=(%5.1f x %5.1f)  角度=%6.1f deg\n",
                        tag, count, r.center.x, r.center.y,
                        r.size.width, r.size.height, r.angle);
            ++count;
        }
    };

    detect(blueMask, cv::Scalar(0, 255, 255), "blue", nBlue);   // 黄色 BGR(0,255,255)
    detect(redMask, cv::Scalar(0, 255, 0), "red", nRed);        // 绿色 BGR(0,255,0)

    std::printf("[任务一] 蓝色区域 %d 个，红色区域 %d 个\n", nBlue, nRed);
    cv::imwrite(outPath, out);
    std::printf("[任务一] 结果已保存: %s\n", outPath.c_str());
    return out;
}

// 任务二：红色光晕 + 过曝白色核心 -> 形态学 -> 按形状/方向过滤出灯条
cv::Mat task2(const std::string& inPath, const std::string& outPath) {
    cv::Mat src = cv::imread(inPath, cv::IMREAD_COLOR);
    if (src.empty()) {
        std::cerr << "[任务二] 读取失败: " << inPath << std::endl;
        return {};
    }
    std::printf("\n===== 任务二：装甲板灯条 =====\n");
    std::printf("输入: %s  (%d x %d)\n", inPath.c_str(), src.cols, src.rows);

    // 灯条是红色 LED：红色光晕 + 中心过曝发白，两种特征取并集更稳
    std::vector<cv::Mat> bgr;
    cv::split(src, bgr);                        // bgr[0]=B, bgr[1]=G, bgr[2]=R
    cv::Mat b16, g16, r16;
    bgr[0].convertTo(b16, CV_16S);              // 用有符号 16 位相减，避免 uint8 下溢
    bgr[1].convertTo(g16, CV_16S);
    bgr[2].convertTo(r16, CV_16S);
    cv::Mat rg, rb;
    cv::subtract(r16, g16, rg);
    cv::subtract(r16, b16, rb);
    cv::Mat redHalo = (r16 >= 110) & (rg >= 35) & (rb >= 35);

    cv::Mat hsv;
    cv::cvtColor(src, hsv, cv::COLOR_BGR2HSV);
    std::vector<cv::Mat> hsvCh;
    cv::split(hsv, hsvCh);                      // hsvCh[1]=S, hsvCh[2]=V
    cv::Mat core = (hsvCh[2] >= 235) & (hsvCh[1] <= 70);

    cv::Mat mask;
    cv::bitwise_or(redHalo, core, mask);
    const cv::Mat kernel = cv::getStructuringElement(cv::MORPH_RECT, cv::Size(3, 3));
    cv::morphologyEx(mask, mask, cv::MORPH_CLOSE, kernel);   // 光晕与白色核心连成一条
    cv::morphologyEx(mask, mask, cv::MORPH_OPEN, kernel);

    std::vector<std::vector<cv::Point>> contours;
    cv::findContours(mask, contours, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_SIMPLE);

    // 灯条特征：细长、长 30~130 像素、形状实、接近竖直
    std::vector<cv::RotatedRect> bars;
    std::printf("  候选区域判定：\n");
    for (const auto& c : contours) {
        const double area = cv::contourArea(c);
        if (area < 60.0) continue;

        const cv::RotatedRect r = cv::minAreaRect(c);
        const double w = r.size.width, h = r.size.height;
        const double longSide = std::max(w, h);
        const double shortSide = std::min(w, h);
        if (shortSide < 2.0) continue;

        const double ratio = longSide / shortSide;
        const double fill = area / (w * h + 1e-6);   // 填充率：轮廓面积 / 外接矩形面积

        // minAreaRect 的 angle 对应 width 边；width < height 时长轴是 height 边，要 +90
        double axis = (w >= h) ? r.angle : r.angle + 90.0;
        axis = std::fmod(axis + 180.0, 180.0);
        const double devFromVertical = std::fabs(axis - 90.0);

        const bool ok = (ratio >= 2.5) && (longSide >= 30.0 && longSide <= 130.0) &&
                        (fill >= 0.30) && (devFromVertical <= 35.0);
        std::printf("   (%6.1f,%6.1f) %6.1f x %5.1f  长宽比=%5.2f  偏离竖直=%5.1f deg  "
                    "填充率=%4.2f  -> %s\n",
                    r.center.x, r.center.y, longSide, shortSide, ratio,
                    devFromVertical, fill, ok ? "保留" : "丢弃");
        if (ok) bars.push_back(r);
    }

    std::sort(bars.begin(), bars.end(), [](const cv::RotatedRect& a, const cv::RotatedRect& b) {
        return a.center.x < b.center.x;
    });

    cv::Mat out = src.clone();
    for (auto r : bars) {
        r.size.width += 6.0f;      // 稍微外扩，框看起来更完整
        r.size.height += 6.0f;
        cv::Point2f pts[4];
        r.points(pts);
        std::vector<cv::Point> poly;
        for (const auto& p : pts) poly.push_back(cv::Point(cvRound(p.x), cvRound(p.y)));
        cv::polylines(out, poly, true, cv::Scalar(0, 0, 0), 4, cv::LINE_AA);      // 深色描边
        cv::polylines(out, poly, true, cv::Scalar(0, 255, 0), 2, cv::LINE_AA);    // 绿框
    }

    std::printf("[任务二] 检测到灯条 %zu 根\n", bars.size());
    cv::imwrite(outPath, out);
    std::printf("[任务二] 结果已保存: %s\n", outPath.c_str());
    return out;
}

}  // namespace

int main() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif

    const std::string img1 = findImage("2.png");
    const std::string img2 = findImage("3.jpg");

    task1(img1, makeOutPath(img1, "result1.png"));
    task2(img2, makeOutPath(img2, "result2.png"));

    std::printf("\n全部完成。结果图在 results/ 目录下。\n");
    return 0;
}
