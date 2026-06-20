#ifndef IMAGESCANNER_H
#define IMAGESCANNER_H

#include <opencv2/opencv.hpp>
#include <vector>
#include <string>

class ImageScanner
{
public:
    ImageScanner();
    ~ImageScanner();

    void setRemoveTableLines(bool enabled);
    void setRemoveGridBackground(bool enabled);
    bool getRemoveTableLines() const;
    bool getRemoveGridBackground() const;

    cv::Mat loadImage(const std::string& path);
    cv::Mat preprocess(const cv::Mat& image);
    cv::Mat adaptiveBinarization(const cv::Mat& image);
    cv::Mat morphologicalDenoise(const cv::Mat& image);
    cv::Mat perspectiveCorrection(const cv::Mat& image);

    cv::Mat detectHorizontalLines(const cv::Mat& binary);
    cv::Mat detectVerticalLines(const cv::Mat& binary);
    cv::Mat removeTableLines(const cv::Mat& binary);
    cv::Mat removeCheckeredBackground(const cv::Mat& image);
    cv::Mat enhanceTextRegions(const cv::Mat& binary);
    cv::Mat inpaintRemovedLines(const cv::Mat& binary, const cv::Mat& lineMask);

    cv::Mat process(const cv::Mat& image);
    cv::Mat processAdvanced(const cv::Mat& image);
    bool saveImage(const cv::Mat& image, const std::string& path);

private:
    bool m_removeTableLines;
    bool m_removeGridBackground;

    std::vector<cv::Point> detectDocumentCorners(const cv::Mat& image);
    std::vector<cv::Point> orderCorners(const std::vector<cv::Point>& corners);
    double angle(const cv::Point& pt1, const cv::Point& pt2, const cv::Point& pt0);

    cv::Mat createHorizontalKernel(int width, int height);
    cv::Mat createVerticalKernel(int width, int height);
    cv::Mat removeThinLines(const cv::Mat& binary, int minLength, bool horizontal);
};

#endif
