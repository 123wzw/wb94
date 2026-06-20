#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
OCR Engine - Tesseract 文字识别引擎
支持中英文识别，可导出为 TXT 或 DOCX 格式
"""

import argparse
import sys
import os
import io
import codecs

try:
    import pytesseract
    from PIL import Image
except ImportError as e:
    print(f"Error: Missing required library: {e}", file=sys.stderr)
    print("Please install required libraries: pip install pytesseract pillow python-docx", file=sys.stderr)
    sys.exit(1)

try:
    from docx import Document
    from docx.shared import Pt
    from docx.enum.text import WD_PARAGRAPH_ALIGNMENT
    DOCX_AVAILABLE = True
except ImportError:
    DOCX_AVAILABLE = False


def setup_tesseract_path():
    """
    设置 Tesseract 可执行文件路径（Windows 专用）
    """
    if sys.platform.startswith('win'):
        possible_paths = [
            r'C:\Program Files\Tesseract-OCR\tesseract.exe',
            r'C:\Program Files (x86)\Tesseract-OCR\tesseract.exe',
            r'C:\Users\%s\AppData\Local\Programs\Tesseract-OCR\tesseract.exe' % os.environ.get('USERNAME', ''),
        ]
        
        for path in possible_paths:
            if os.path.exists(path):
                pytesseract.pytesseract.tesseract_cmd = path
                return True
        
        print("Warning: Tesseract executable not found in standard paths.", file=sys.stderr)
        print("Please ensure Tesseract is installed and in PATH.", file=sys.stderr)
        return False
    return True


def preprocess_image(image_path):
    """
    预处理图像以提高 OCR 识别率
    """
    try:
        image = Image.open(image_path)
        
        if image.mode != 'L':
            image = image.convert('L')
        
        return image
    except Exception as e:
        print(f"Error preprocessing image: {e}", file=sys.stderr)
        return None


def perform_ocr(image_path, language='chi_sim+eng'):
    """
    执行 OCR 文字识别
    
    Args:
        image_path: 图片路径
        language: 识别语言，如 'chi_sim+eng', 'eng', 'chi_tra+eng'
    
    Returns:
        识别的文本字符串
    """
    setup_tesseract_path()
    
    image = preprocess_image(image_path)
    if image is None:
        return None
    
    try:
        custom_config = r'--oem 3 --psm 6'
        text = pytesseract.image_to_string(
            image,
            lang=language,
            config=custom_config
        )
        return text
    except pytesseract.TesseractNotFoundError:
        print("Error: Tesseract is not installed or not in PATH.", file=sys.stderr)
        print("Please install Tesseract OCR from: https://github.com/UB-Mannheim/tesseract/wiki", file=sys.stderr)
        return None
    except pytesseract.TesseractError as e:
        print(f"Error: Tesseract error - {e}", file=sys.stderr)
        return None
    except Exception as e:
        print(f"Error during OCR: {e}", file=sys.stderr)
        return None


def export_to_txt(text, output_path):
    """
    导出文本到 TXT 文件
    
    Args:
        text: 要导出的文本
        output_path: 输出文件路径
    
    Returns:
        是否成功
    """
    try:
        with codecs.open(output_path, 'w', 'utf-8') as f:
            f.write(text)
        return True
    except Exception as e:
        print(f"Error exporting to TXT: {e}", file=sys.stderr)
        return False


def export_to_docx(text, output_path):
    """
    导出文本到 DOCX 文件
    
    Args:
        text: 要导出的文本
        output_path: 输出文件路径
    
    Returns:
        是否成功
    """
    if not DOCX_AVAILABLE:
        print("Error: python-docx library is not installed.", file=sys.stderr)
        print("Please install it with: pip install python-docx", file=sys.stderr)
        return False
    
    try:
        doc = Document()
        
        paragraphs = text.split('\n')
        
        for para_text in paragraphs:
            if para_text.strip():
                paragraph = doc.add_paragraph()
                
                run = paragraph.add_run(para_text)
                run.font.name = 'SimSun'
                run.font.size = Pt(11)
                
                paragraph.alignment = WD_PARAGRAPH_ALIGNMENT.LEFT
        
        doc.save(output_path)
        return True
    except Exception as e:
        print(f"Error exporting to DOCX: {e}", file=sys.stderr)
        return False


def read_text_from_file(file_path):
    """
    从文件读取文本
    
    Args:
        file_path: 文本文件路径
    
    Returns:
        读取的文本
    """
    try:
        with codecs.open(file_path, 'r', 'utf-8') as f:
            return f.read()
    except Exception as e:
        print(f"Error reading text file: {e}", file=sys.stderr)
        return None


def main():
    parser = argparse.ArgumentParser(description='OCR Engine - Tesseract Text Recognition')
    parser.add_argument('--image', type=str, help='Path to the image file for OCR')
    parser.add_argument('--lang', type=str, default='chi_sim+eng', 
                        help='Language(s) for OCR (e.g., chi_sim+eng, eng, chi_tra+eng)')
    parser.add_argument('--export-docx', action='store_true', 
                        help='Export text to DOCX format')
    parser.add_argument('--text', type=str, 
                        help='Path to text file for DOCX export')
    parser.add_argument('--output', type=str, help='Output file path')
    
    args = parser.parse_args()
    
    if args.export_docx:
        if not args.text or not args.output:
            print("Error: --text and --output are required for DOCX export", file=sys.stderr)
            sys.exit(1)
        
        text = read_text_from_file(args.text)
        if text is None:
            sys.exit(1)
        
        success = export_to_docx(text, args.output)
        sys.exit(0 if success else 1)
    
    else:
        if not args.image:
            parser.print_help()
            sys.exit(1)
        
        text = perform_ocr(args.image, args.lang)
        if text is None:
            sys.exit(1)
        
        if args.output:
            export_to_txt(text, args.output)
        
        sys.stdout.write(text)
        sys.stdout.flush()
        sys.exit(0)


if __name__ == '__main__':
    main()
