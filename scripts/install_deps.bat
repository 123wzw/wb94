@echo off
echo ========================================
echo  Installing Python OCR Dependencies
echo ========================================
echo.

echo [1/3] Upgrading pip...
python -m pip install --upgrade pip

echo.
echo [2/3] Installing core libraries...
python -m pip install pytesseract>=0.3.10
python -m pip install Pillow>=9.0.0
python -m pip install python-docx>=0.8.11

echo.
echo [3/3] Verifying installation...
python -c "import pytesseract; print('pytesseract:', pytesseract.__version__)"
python -c "from PIL import Image; print('Pillow: OK')"
python -c "from docx import Document; print('python-docx: OK')"

echo.
echo ========================================
echo  Installation Complete!
echo ========================================
echo.
echo Note: Make sure Tesseract OCR is installed on your system.
echo Download: https://github.com/UB-Mannheim/tesseract/wiki
echo.
pause
