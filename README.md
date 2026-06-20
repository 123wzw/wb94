# 文档扫描工具 (Document Scanner)

一个基于 C++ Qt + OpenCV + Python Tesseract 的桌面文档扫描与文字识别工具。

## 功能特点

- **图像预处理**：自适应二值化、形态学降噪
- **透视矫正**：自动检测文档边缘并进行透视变换矫正倾斜
- **OCR 文字识别**：支持中英文识别（基于 Tesseract）
- **多格式导出**：支持导出为 .txt 或 .docx 格式
- **友好 GUI**：基于 Qt 的直观图形界面

## 系统架构

```
┌─────────────────────────────────────────────────────────────┐
│                    Qt GUI (C++)                             │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────────────┐  │
│  │  图片上传   │  │  图像处理   │  │  识别结果/导出      │  │
│  └─────────────┘  └─────────────┘  └─────────────────────┘  │
└──────────────────────────┬──────────────────────────────────┘
                           │
                           │ 调用
                           ▼
┌─────────────────────────────────────────────────────────────┐
│                  OpenCV 图像处理 (C++)                       │
│  ┌─────────────────┐  ┌──────────────┐  ┌────────────────┐ │
│  │ 透视变换矫正    │  │ 自适应二值化 │  │ 形态学降噪      │ │
│  └─────────────────┘  └──────────────┘  └────────────────┘ │
└──────────────────────────┬──────────────────────────────────┘
                           │
                           │ 处理后图片
                           ▼
┌─────────────────────────────────────────────────────────────┐
│               Python Tesseract OCR 引擎                      │
│  ┌──────────────┐  ┌──────────────┐  ┌────────────────────┐ │
│  │ pytesseract  │  │ PIL 预处理   │  │ DOCX 导出 (docx)   │ │
│  └──────────────┘  └──────────────┘  └────────────────────┘ │
└─────────────────────────────────────────────────────────────┘
```

## 环境要求

### C++ 开发环境
- **CMake** >= 3.16
- **Qt** >= 6.0 (Qt6::Core, Qt6::Gui, Qt6::Widgets)
- **OpenCV** >= 4.0
- **C++ 编译器**：MSVC 2019/2022 或 MinGW

### Python 环境
- **Python** >= 3.7
- **pytesseract** >= 0.3.10
- **Pillow** >= 9.0.0
- **python-docx** >= 0.8.11

### 系统依赖
- **Tesseract OCR**：需安装并添加中文语言包
  - Windows 下载：https://github.com/UB-Mannheim/tesseract/wiki
  - 安装时勾选：Chinese (Simplified) 和 Chinese (Traditional)

## 项目结构

```
wb94/
├── CMakeLists.txt              # CMake 构建配置
├── build.bat                   # Windows 构建脚本
├── README.md                   # 项目说明文档
├── src/                        # C++ 源代码
│   ├── main.cpp               # 程序入口
│   ├── mainwindow.h           # 主窗口头文件
│   ├── mainwindow.cpp         # 主窗口实现
│   ├── mainwindow.ui          # Qt UI 设计文件
│   ├── imagescanner.h         # 图像处理模块头文件
│   ├── imagescanner.cpp       # 图像处理模块实现
│   ├── ocrexporter.h          # OCR 导出模块头文件
│   └── ocrexporter.cpp        # OCR 导出模块实现
└── scripts/                    # Python 脚本
    ├── ocr_engine.py          # OCR 引擎主脚本
    ├── requirements.txt       # Python 依赖列表
    └── install_deps.bat       # Python 依赖安装脚本
```

## 快速开始

### 1. 安装 Python 依赖

```bash
cd scripts
install_deps.bat
```

或手动安装：

```bash
pip install pytesseract>=0.3.10 Pillow>=9.0.0 python-docx>=0.8.11
```

### 2. 安装 Tesseract OCR

1. 从 https://github.com/UB-Mannheim/tesseract/wiki 下载安装程序
2. 安装时选择中文语言包（chi_sim, chi_tra）
3. 确保安装路径添加到系统 PATH，或使用默认路径：
   - `C:\Program Files\Tesseract-OCR\`

### 3. 构建 C++ 项目

#### 方法一：使用构建脚本

1. 编辑 `build.bat`，修改 `CMAKE_PREFIX_PATH` 为实际的 Qt 安装路径
2. 运行：

```bash
build.bat
```

#### 方法二：手动构建

```bash
mkdir build
cd build
cmake .. -DCMAKE_PREFIX_PATH="C:/Qt/6.x.x/msvc2019_64"
cmake --build . --config Release
```

### 4. 运行程序

构建完成后，可执行文件位于：

```
build/Release/DocumentScanner.exe
```

**注意**：确保 `scripts` 文件夹与可执行文件在同一目录，或正确设置路径。

## 使用说明

### 工作流程

1. **上传图片**：点击"上传图片"按钮，选择要处理的文档照片
2. **图像处理**：点击"图像处理"，系统将自动进行：
   - 文档边缘检测
   - 透视变换矫正
   - 自适应二值化
   - 形态学降噪
3. **选择语言**：从下拉菜单选择识别语言
4. **文字识别**：点击"文字识别"进行 OCR
5. **导出结果**：选择导出为 TXT 或 DOCX 格式

### 支持的语言选项

| 选项 | 语言代码 | 说明 |
|------|---------|------|
| 简体中文 + 英文 | `chi_sim+eng` | 默认，适合中英文混合文档 |
| 仅英文 | `eng` | 纯英文文档 |
| 仅简体中文 | `chi_sim` | 纯简体中文文档 |
| 繁体中文 + 英文 | `chi_tra+eng` | 繁体中英文混合 |

### 图像处理说明

#### 透视矫正
- 使用 Canny 边缘检测识别文档边缘
- 使用轮廓检测和多边形逼近找到文档四角
- 通过透视变换将倾斜文档矫正为正视图

#### 自适应二值化
- 使用高斯加权自适应阈值
- 有效处理不均匀光照和阴影问题
- 参数：块大小 25x25，常数偏移 10

#### 形态学降噪
- 闭运算（先膨胀后腐蚀）：填充小黑洞
- 开运算（先腐蚀后膨胀）：去除小白点
- 使用椭圆结构元素进行精细处理

## 核心 API 说明

### ImageScanner 类 ([imagescanner.cpp](file:///d:/桌面/wabiaozhu/wb/wb94/src/imagescanner.cpp))

```cpp
// 加载图片
cv::Mat loadImage(const std::string& path);

// 完整处理流程
cv::Mat process(const cv::Mat& image);

// 透视矫正
cv::Mat perspectiveCorrection(const cv::Mat& image);

// 自适应二值化
cv::Mat adaptiveBinarization(const cv::Mat& image);

// 形态学降噪
cv::Mat morphologicalDenoise(const cv::Mat& image);
```

### OcrExporter 类 ([ocrexporter.cpp](file:///d:/桌面/wabiaozhu/wb/wb94/src/ocrexporter.cpp))

```cpp
// 执行 OCR 识别
QString performOcr(const QString& imagePath);

// 导出为 TXT
bool exportToTxt(const QString& text, const QString& outputPath);

// 导出为 DOCX
bool exportToDocx(const QString& text, const QString& outputPath);

// 设置识别语言
void setLanguage(const QString& lang);
```

### Python OCR 引擎 ([ocr_engine.py](file:///d:/桌面/wabiaozhu/wb/wb94/scripts/ocr_engine.py))

```bash
# OCR 识别
python ocr_engine.py --image <image_path> --lang chi_sim+eng

# 导出 DOCX
python ocr_engine.py --export-docx --text <txt_path> --output <docx_path>
```

## 常见问题

### 1. CMake 找不到 Qt

错误：`Could NOT find Qt6`

解决：设置 `CMAKE_PREFIX_PATH` 为 Qt 安装路径：

```bash
cmake .. -DCMAKE_PREFIX_PATH="C:/Qt/6.5.0/msvc2019_64"
```

### 2. CMake 找不到 OpenCV

错误：`Could NOT find OpenCV`

解决：设置 OpenCV 路径：

```bash
cmake .. -DOpenCV_DIR="C:/opencv/build"
```

### 3. OCR 识别失败，提示找不到 Tesseract

确保：
1. Tesseract 已正确安装
2. 安装了对应的语言包
3. 安装路径已添加到系统 PATH
4. 或修改 `ocr_engine.py` 中的 `pytesseract.pytesseract.tesseract_cmd`

### 4. 中文识别乱码或不准确

1. 确认安装了 `chi_sim` 语言包
2. 检查语言设置是否正确
3. 确保图像处理步骤正常执行（二值化效果好的图片识别率更高）

## 性能优化建议

1. **图片尺寸**：建议文档图片长边在 1000-3000 像素之间
2. **图片质量**：光线充足、对比度高的图片识别效果更好
3. **语言选择**：只选择需要的语言可以提高识别速度

## 许可证

本项目仅供学习和研究使用。

## 参考资料

- [Qt 文档](https://doc.qt.io/)
- [OpenCV 文档](https://docs.opencv.org/)
- [Tesseract 文档](https://github.com/tesseract-ocr/tesseract)
- [pytesseract](https://github.com/madmaze/pytesseract)
- [python-docx](https://python-docx.readthedocs.io/)
