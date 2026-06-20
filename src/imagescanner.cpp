#include "imagescanner.h"
#include <algorithm>
#include <cmath>
#include <numeric>

ImageScanner::ImageScanner()
    : m_removeTableLines(true)
    , m_removeGridBackground(true)
{}

ImageScanner::~ImageScanner() {}

void ImageScanner::setRemoveTableLines(bool enabled)
{
    m_removeTableLines = enabled;
}

void ImageScanner::setRemoveGridBackground(bool enabled)
{
    m_removeGridBackground = enabled;
}

bool ImageScanner::getRemoveTableLines() const
{
    return m_removeTableLines;
}

bool ImageScanner::getRemoveGridBackground() const
{
    return m_removeGridBackground;
}

cv::Mat ImageScanner::loadImage(const std::string& path)
{
    return cv::imread(path, cv::IMREAD_COLOR);
}

cv::Mat ImageScanner::preprocess(const cv::Mat& image)
{
    if (image.empty()) return cv::Mat();

    cv::Mat gray;
    if (image.channels() == 3) {
        cv::cvtColor(image, gray, cv::COLOR_BGR2GRAY);
    } else {
        gray = image.clone();
    }

    cv::Mat denoised;
    cv::GaussianBlur(gray, denoised, cv::Size(3, 3), 0);

    cv::Mat equalized;
    cv::equalizeHist(denoised, equalized);

    return equalized;
}

cv::Mat ImageScanner::adaptiveBinarization(const cv::Mat& image)
{
    if (image.empty()) return cv::Mat();

    cv::Mat gray;
    if (image.channels() == 3) {
        cv::cvtColor(image, gray, cv::COLOR_BGR2GRAY);
    } else {
        gray = image.clone();
    }

    cv::Mat binary;
    cv::adaptiveThreshold(
        gray,
        binary,
        255,
        cv::ADAPTIVE_THRESH_GAUSSIAN_C,
        cv::THRESH_BINARY,
        35,
        15
    );

    return binary;
}

cv::Mat ImageScanner::morphologicalDenoise(const cv::Mat& image)
{
    if (image.empty()) return cv::Mat();

    cv::Mat result;

    cv::Mat kernel_close = cv::getStructuringElement(cv::MORPH_RECT, cv::Size(2, 2));
    cv::morphologyEx(image, result, cv::MORPH_CLOSE, kernel_close);

    cv::Mat kernel_open = cv::getStructuringElement(cv::MORPH_RECT, cv::Size(2, 2));
    cv::morphologyEx(result, result, cv::MORPH_OPEN, kernel_open);

    cv::Mat kernel_med = cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(1, 1));
    cv::morphologyEx(result, result, cv::MORPH_ERODE, kernel_med);
    cv::morphologyEx(result, result, cv::MORPH_DILATE, kernel_med);

    return result;
}

cv::Mat ImageScanner::createHorizontalKernel(int width, int height)
{
    return cv::getStructuringElement(cv::MORPH_RECT, cv::Size(width, height));
}

cv::Mat ImageScanner::createVerticalKernel(int width, int height)
{
    return cv::getStructuringElement(cv::MORPH_RECT, cv::Size(width, height));
}

cv::Mat ImageScanner::detectHorizontalLines(const cv::Mat& binary)
{
    if (binary.empty()) return cv::Mat();

    cv::Mat inverted;
    cv::bitwise_not(binary, inverted);

    int cols = inverted.cols;
    int horizontalSize = cols / 15;

    cv::Mat horizontalKernel = createHorizontalKernel(horizontalSize, 1);

    cv::Mat horizontalLines;
    cv::morphologyEx(inverted, horizontalLines, cv::MORPH_OPEN, horizontalKernel);

    cv::Mat dilatedHorizontal;
    cv::Mat dilateKernel = createHorizontalKernel(2, 3);
    cv::dilate(horizontalLines, dilatedHorizontal, dilateKernel, cv::Point(-1, -1), 1);

    cv::bitwise_not(dilatedHorizontal, horizontalLines);

    return horizontalLines;
}

cv::Mat ImageScanner::detectVerticalLines(const cv::Mat& binary)
{
    if (binary.empty()) return cv::Mat();

    cv::Mat inverted;
    cv::bitwise_not(binary, inverted);

    int rows = inverted.rows;
    int verticalSize = rows / 15;

    cv::Mat verticalKernel = createVerticalKernel(1, verticalSize);

    cv::Mat verticalLines;
    cv::morphologyEx(inverted, verticalLines, cv::MORPH_OPEN, verticalKernel);

    cv::Mat dilatedVertical;
    cv::Mat dilateKernel = createVerticalKernel(3, 2);
    cv::dilate(verticalLines, dilatedVertical, dilateKernel, cv::Point(-1, -1), 1);

    cv::bitwise_not(dilatedVertical, verticalLines);

    return verticalLines;
}

cv::Mat ImageScanner::removeThinLines(const cv::Mat& binary, int minLength, bool horizontal)
{
    if (binary.empty()) return cv::Mat();

    cv::Mat inverted;
    cv::bitwise_not(binary, inverted);

    std::vector<std::vector<cv::Point>> contours;
    cv::findContours(inverted, contours, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_SIMPLE);

    cv::Mat lineMask = cv::Mat::zeros(inverted.size(), CV_8UC1);

    for (const auto& contour : contours) {
        if (contour.size() < 2) continue;

        cv::RotatedRect rect = cv::minAreaRect(contour);
        cv::Size2f rectSize = rect.size;
        float width = rectSize.width;
        float height = rectSize.height;
        float aspectRatio, length;

        if (horizontal) {
            aspectRatio = std::max(width, height) / std::min(width, height);
            length = std::max(width, height);

            if (aspectRatio > 5.0f && length > minLength && height < 15) {
                cv::drawContours(lineMask, std::vector<std::vector<cv::Point>>{contour}, -1, cv::Scalar(255), -1);
            }
        } else {
            aspectRatio = std::max(width, height) / std::min(width, height);
            length = std::max(width, height);

            if (aspectRatio > 5.0f && length > minLength && width < 15) {
                cv::drawContours(lineMask, std::vector<std::vector<cv::Point>>{contour}, -1, cv::Scalar(255), -1);
            }
        }
    }

    cv::Mat kernel = cv::getStructuringElement(cv::MORPH_RECT, cv::Size(3, 3));
    cv::dilate(lineMask, lineMask, kernel);

    cv::Mat result;
    cv::bitwise_or(inverted, lineMask, result);
    cv::bitwise_not(result, result);

    return result;
}

cv::Mat ImageScanner::removeTableLines(const cv::Mat& binary)
{
    if (binary.empty()) return cv::Mat();

    cv::Mat horizontalLines = detectHorizontalLines(binary);
    cv::Mat verticalLines = detectVerticalLines(binary);

    cv::Mat allLines;
    cv::bitwise_and(horizontalLines, verticalLines, allLines);

    cv::Mat result;
    cv::bitwise_and(binary, allLines, result);

    result = removeThinLines(result, binary.cols / 20, true);
    result = removeThinLines(result, binary.rows / 20, false);

    cv::Mat lineMask;
    cv::bitwise_not(allLines, lineMask);
    result = inpaintRemovedLines(result, lineMask);

    return result;
}

cv::Mat ImageScanner::inpaintRemovedLines(const cv::Mat& binary, const cv::Mat& lineMask)
{
    if (binary.empty() || lineMask.empty()) return binary;

    cv::Mat gray;
    if (binary.channels() == 3) {
        cv::cvtColor(binary, gray, cv::COLOR_BGR2GRAY);
    } else {
        gray = binary.clone();
    }

    cv::Mat mask8u;
    if (lineMask.channels() == 3) {
        cv::cvtColor(lineMask, mask8u, cv::COLOR_BGR2GRAY);
    } else {
        mask8u = lineMask.clone();
    }

    cv::Mat mask;
    cv::bitwise_not(mask8u, mask);

    cv::Mat inpainted;
    if (cv::countNonZero(mask) > 0) {
        cv::inpaint(gray, mask, inpainted, 3, cv::INPAINT_TELEA);

        cv::Mat binaryInpainted;
        cv::threshold(inpainted, binaryInpainted, 200, 255, cv::THRESH_BINARY);
        return binaryInpainted;
    }

    return gray;
}

cv::Mat ImageScanner::removeCheckeredBackground(const cv::Mat& image)
{
    if (image.empty()) return cv::Mat();

    cv::Mat gray;
    if (image.channels() == 3) {
        cv::cvtColor(image, gray, cv::COLOR_BGR2GRAY);
    } else {
        gray = image.clone();
    }

    cv::Mat blurred_large;
    cv::GaussianBlur(gray, blurred_large, cv::Size(31, 31), 0);

    cv::Mat backgroundRemoved;
    cv::divide(gray, blurred_large, backgroundRemoved, 255.0);

    cv::Mat normalized;
    cv::normalize(backgroundRemoved, normalized, 0, 255, cv::NORM_MINMAX);

    cv::Mat binary;
    cv::adaptiveThreshold(
        normalized,
        binary,
        255,
        cv::ADAPTIVE_THRESH_GAUSSIAN_C,
        cv::THRESH_BINARY,
        31,
        12
    );

    return binary;
}

cv::Mat ImageScanner::enhanceTextRegions(const cv::Mat& binary)
{
    if (binary.empty()) return cv::Mat();

    cv::Mat inverted;
    cv::bitwise_not(binary, inverted);

    cv::Mat kernel_char = cv::getStructuringElement(cv::MORPH_RECT, cv::Size(3, 3));
    cv::Mat closed;
    cv::morphologyEx(inverted, closed, cv::MORPH_CLOSE, kernel_char);

    std::vector<std::vector<cv::Point>> contours;
    cv::findContours(closed, contours, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_SIMPLE);

    std::vector<double> widths, heights, areas;
    for (const auto& c : contours) {
        cv::Rect r = cv::boundingRect(c);
        if (r.area() > 10) {
            widths.push_back(r.width);
            heights.push_back(r.height);
            areas.push_back(r.area());
        }
    }

    double medianW = 0, medianH = 0, medianA = 0;
    if (!widths.empty()) {
        std::sort(widths.begin(), widths.end());
        std::sort(heights.begin(), heights.end());
        std::sort(areas.begin(), areas.end());
        medianW = widths[widths.size() / 2];
        medianH = heights[heights.size() / 2];
        medianA = areas[areas.size() / 2];
    }

    cv::Mat textMask = cv::Mat::zeros(inverted.size(), CV_8UC1);
    for (const auto& c : contours) {
        cv::Rect r = cv::boundingRect(c);
        double area = r.area();

        if (area < 5) continue;
        if (r.width > binary.cols * 0.8) continue;
        if (r.height > binary.rows * 0.8) continue;

        if (medianW > 0 && medianH > 0) {
            bool widthOk = (r.width >= medianW * 0.15 && r.width <= medianW * 8);
            bool heightOk = (r.height >= medianH * 0.2 && r.height <= medianH * 5);
            bool areaOk = (area >= medianA * 0.05 && area <= medianA * 30);

            double aspectRatio = (double)r.width / std::max((double)r.height, 1.0);
            bool aspectOk = (aspectRatio >= 0.05 && aspectRatio <= 20);

            if (widthOk && heightOk && areaOk && aspectOk) {
                cv::drawContours(textMask, std::vector<std::vector<cv::Point>>{c}, -1, cv::Scalar(255), -1);
            }
        } else {
            if (area > 10 && area < binary.cols * binary.rows * 0.1) {
                cv::drawContours(textMask, std::vector<std::vector<cv::Point>>{c}, -1, cv::Scalar(255), -1);
            }
        }
    }

    cv::Mat kernel_dilate = cv::getStructuringElement(cv::MORPH_RECT, cv::Size(2, 2));
    cv::dilate(textMask, textMask, kernel_dilate);

    cv::Mat enhanced;
    cv::bitwise_and(inverted, textMask, enhanced);
    cv::bitwise_not(enhanced, enhanced);

    return enhanced;
}

std::vector<cv::Point> ImageScanner::orderCorners(const std::vector<cv::Point>& corners)
{
    std::vector<cv::Point> ordered(4);

    std::vector<int> sums(corners.size());
    std::vector<int> diffs(corners.size());

    for (size_t i = 0; i < corners.size(); i++) {
        sums[i] = corners[i].x + corners[i].y;
        diffs[i] = corners[i].x - corners[i].y;
    }

    auto minSumIt = std::min_element(sums.begin(), sums.end());
    auto maxSumIt = std::max_element(sums.begin(), sums.end());
    auto minDiffIt = std::min_element(diffs.begin(), diffs.end());
    auto maxDiffIt = std::max_element(diffs.begin(), diffs.end());

    ordered[0] = corners[minSumIt - sums.begin()];
    ordered[1] = corners[minDiffIt - diffs.begin()];
    ordered[2] = corners[maxSumIt - sums.begin()];
    ordered[3] = corners[maxDiffIt - diffs.begin()];

    return ordered;
}

double ImageScanner::angle(const cv::Point& pt1, const cv::Point& pt2, const cv::Point& pt0)
{
    double dx1 = pt1.x - pt0.x;
    double dy1 = pt1.y - pt0.y;
    double dx2 = pt2.x - pt0.x;
    double dy2 = pt2.y - pt0.y;
    return (dx1 * dx2 + dy1 * dy2) / std::sqrt((dx1 * dx1 + dy1 * dy1) * (dx2 * dx2 + dy2 * dy2) + 1e-10);
}

std::vector<cv::Point> ImageScanner::detectDocumentCorners(const cv::Mat& image)
{
    std::vector<cv::Point> corners;

    if (image.empty()) return corners;

    cv::Mat gray;
    if (image.channels() == 3) {
        cv::cvtColor(image, gray, cv::COLOR_BGR2GRAY);
    } else {
        gray = image.clone();
    }

    cv::Mat blurred;
    cv::GaussianBlur(gray, blurred, cv::Size(5, 5), 0);

    cv::Mat edges;
    cv::Canny(blurred, edges, 50, 150);

    cv::Mat dilated;
    cv::Mat kernel = cv::getStructuringElement(cv::MORPH_RECT, cv::Size(3, 3));
    cv::dilate(edges, dilated, kernel, cv::Point(-1, -1), 2);

    std::vector<std::vector<cv::Point>> contours;
    std::vector<cv::Vec4i> hierarchy;
    cv::findContours(dilated, contours, hierarchy, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_SIMPLE);

    std::sort(contours.begin(), contours.end(), [](const std::vector<cv::Point>& a, const std::vector<cv::Point>& b) {
        return cv::contourArea(a) > cv::contourArea(b);
    });

    for (size_t i = 0; i < contours.size() && i < 10; i++) {
        std::vector<cv::Point> approx;
        double peri = cv::arcLength(contours[i], true);
        cv::approxPolyDP(contours[i], approx, 0.02 * peri, true);

        if (approx.size() == 4) {
            std::vector<cv::Point> hull;
            cv::convexHull(approx, hull);

            if (hull.size() == 4) {
                double area = cv::contourArea(hull);
                double imageArea = image.rows * image.cols;

                if (area > imageArea * 0.1 && area < imageArea * 0.99) {
                    double maxCosine = 0;
                    for (int j = 0; j < 4; j++) {
                        double cosine = std::fabs(angle(
                            hull[(j + 1) % 4],
                            hull[(j + 3) % 4],
                            hull[j]
                        ));
                        maxCosine = std::max(maxCosine, cosine);
                    }

                    if (maxCosine < 0.5) {
                        corners = orderCorners(hull);
                        return corners;
                    }
                }
            }
        }
    }

    int w = image.cols;
    int h = image.rows;
    int margin = std::min(w, h) * 0.02;
    corners.push_back(cv::Point(margin, margin));
    corners.push_back(cv::Point(w - margin, margin));
    corners.push_back(cv::Point(w - margin, h - margin));
    corners.push_back(cv::Point(margin, h - margin));

    return corners;
}

cv::Mat ImageScanner::perspectiveCorrection(const cv::Mat& image)
{
    if (image.empty()) return cv::Mat();

    std::vector<cv::Point> corners = detectDocumentCorners(image);

    if (corners.size() != 4) {
        return image.clone();
    }

    int widthA = std::sqrt(
        std::pow(corners[2].x - corners[3].x, 2) +
        std::pow(corners[2].y - corners[3].y, 2)
    );
    int widthB = std::sqrt(
        std::pow(corners[1].x - corners[0].x, 2) +
        std::pow(corners[1].y - corners[0].y, 2)
    );
    int maxWidth = std::max(widthA, widthB);

    int heightA = std::sqrt(
        std::pow(corners[1].x - corners[2].x, 2) +
        std::pow(corners[1].y - corners[2].y, 2)
    );
    int heightB = std::sqrt(
        std::pow(corners[0].x - corners[3].x, 2) +
        std::pow(corners[0].y - corners[3].y, 2)
    );
    int maxHeight = std::max(heightA, heightB);

    std::vector<cv::Point2f> dstCorners = {
        cv::Point2f(0, 0),
        cv::Point2f(maxWidth - 1, 0),
        cv::Point2f(maxWidth - 1, maxHeight - 1),
        cv::Point2f(0, maxHeight - 1)
    };

    std::vector<cv::Point2f> srcCorners;
    for (const auto& p : corners) {
        srcCorners.push_back(cv::Point2f(p.x, p.y));
    }

    cv::Mat M = cv::getPerspectiveTransform(srcCorners, dstCorners);
    cv::Mat warped;
    cv::warpPerspective(image, warped, M, cv::Size(maxWidth, maxHeight));

    return warped;
}

cv::Mat ImageScanner::process(const cv::Mat& image)
{
    if (image.empty()) return cv::Mat();

    cv::Mat corrected = perspectiveCorrection(image);
    cv::Mat preprocessed = preprocess(corrected);
    cv::Mat binary = adaptiveBinarization(preprocessed);

    if (m_removeGridBackground) {
        cv::Mat gridRemoved = removeCheckeredBackground(corrected);
        cv::bitwise_and(binary, gridRemoved, binary);
    }

    if (m_removeTableLines) {
        binary = removeTableLines(binary);
    }

    binary = enhanceTextRegions(binary);
    cv::Mat denoised = morphologicalDenoise(binary);

    return denoised;
}

cv::Mat ImageScanner::processAdvanced(const cv::Mat& image)
{
    if (image.empty()) return cv::Mat();

    cv::Mat corrected = perspectiveCorrection(image);

    cv::Mat binary1 = adaptiveBinarization(preprocess(corrected));

    cv::Mat binary2 = removeCheckeredBackground(corrected);

    cv::Mat binary;
    cv::bitwise_and(binary1, binary2, binary);

    if (m_removeTableLines) {
        binary = removeTableLines(binary);
    }

    binary = enhanceTextRegions(binary);

    cv::Mat denoised = morphologicalDenoise(binary);

    return denoised;
}

bool ImageScanner::saveImage(const cv::Mat& image, const std::string& path)
{
    if (image.empty()) return false;
    return cv::imwrite(path, image);
}
