#!/usr/bin/env python3
"""Render Featureful's multiplayer scoreboard text with Xash3D's engine console font."""
from __future__ import annotations

import argparse
from pathlib import Path


def patch_header(path: Path) -> None:
    source = path.read_text(encoding="utf-8-sig")
    if "char _engineText[512]" not in source:
        anchor = "\tbool _useFgColorAsImageColor;\n"
        if anchor not in source:
            raise SystemExit("Could not locate CLabelHeader font state")
        source = source.replace(
            anchor,
            anchor + "\tchar _engineText[512] = {0};\n\tchar _engineText2[128] = {0};\n",
            1,
        )

    source = source.replace("Label\t\t\tm_TitleLabel;", "CLabelHeader\t\tm_TitleLabel;", 1)

    old_text = """\t\t_dualImage->GetImage(0)->setText(text);

\t\t// calculate the text size
\t\tFont *font = _dualImage->GetImage(0)->getFont();
\t\t_gap = 0;
\t\tfor (const char *ch = text; *ch != 0; ch++)
\t\t{
\t\t\tint a, b, c;
\t\t\tfont->getCharABCwide(*ch, a, b, c);
\t\t\t_gap += (a + b + c);
\t\t}

\t\t_gap += XRES(5);
"""
    new_text = """\t\t_dualImage->GetImage(0)->setText(text);
\t\tstrncpy(_engineText, text ? text : "", sizeof(_engineText) - 1);
\t\t_engineText[sizeof(_engineText) - 1] = 0;
\t\t_gap = XRES(5);
"""
    if old_text in source:
        source = source.replace(old_text, new_text, 1)
    elif new_text not in source:
        raise SystemExit("Could not locate CLabelHeader::setText font metrics block")

    old_text2 = """\tvoid setText2(const char *text)
\t{
\t\t_dualImage->GetImage(1)->setText(text);
\t}
"""
    new_text2 = """\tvoid setText2(const char *text)
\t{
\t\tstrncpy(_engineText2, text ? text : "", sizeof(_engineText2) - 1);
\t\t_engineText2[sizeof(_engineText2) - 1] = 0;
\t\t_dualImage->GetImage(1)->setText(text ? text : "");
\t}
"""
    if old_text2 in source:
        source = source.replace(old_text2, new_text2, 1)
    elif new_text2 not in source:
        raise SystemExit("Could not locate CLabelHeader::setText2")

    old_size = """\tvoid getTextSize(int &wide, int &tall)
\t{
\t\t_dualImage->getSize(wide, tall);
\t}
"""
    new_size = """\tvoid getTextSize(int &wide, int &tall)
\t{
\t\tint firstWidth = 0, firstHeight = 0;
\t\tint secondWidth = 0, secondHeight = 0;
\t\tGetConsoleStringSize(_engineText, &firstWidth, &firstHeight);
\t\tGetConsoleStringSize(_engineText2, &secondWidth, &secondHeight);
\t\twide = firstWidth + secondWidth;
\t\ttall = Q_max(firstHeight, secondHeight);
\t}
"""
    if old_size in source:
        source = source.replace(old_size, new_size, 1)
    elif new_size not in source:
        raise SystemExit("Could not locate CLabelHeader::getTextSize")

    if "char _engineText[512]" not in source or "CLabelHeader\t\tm_TitleLabel;" not in source:
        raise SystemExit("Scoreboard header font fields/title conversion were not applied")
    path.write_text(source, encoding="utf-8")


def patch_cpp(path: Path) -> None:
    source = path.read_text(encoding="utf-8-sig")
    start = source.find("void CLabelHeader::paint()")
    end = source.find("void CLabelHeader::calcAlignment", start)
    if start < 0 or end < 0:
        raise SystemExit("Could not locate CLabelHeader::paint implementation")

    old_paint = source[start:end]
    if "DrawConsoleString(" not in old_paint:
        new_paint = r'''void CLabelHeader::paint()
{
    Color oldFg;
    getFgColor(oldFg);

    if (gViewPort->GetScoreBoard()->m_iHighlightRow == _row)
        setFgColor(255, 255, 255, 0);

    Color drawFg;
    getFgColor(drawFg);

    // Xash3D engine text has no VGUI clip rectangle, so trim to the cell.
    char first[sizeof(_engineText)];
    char second[sizeof(_engineText2)];
    strncpy(first, _engineText, sizeof(first) - 1);
    first[sizeof(first) - 1] = 0;
    strncpy(second, _engineText2, sizeof(second) - 1);
    second[sizeof(second) - 1] = 0;

    const int cellWidth = getWide();
    // The second string is the team/player-count suffix. Trim it first so
    // a narrow column never erases the actual team label.
    while (second[0] && ConsoleStringLen(first) + ConsoleStringLen(second) > cellWidth)
        second[strlen(second) - 1] = 0;
    while (first[0] && ConsoleStringLen(first) + ConsoleStringLen(second) > cellWidth)
        first[strlen(first) - 1] = 0;

    int firstWidth = 0, firstHeight = 0;
    int secondWidth = 0, secondHeight = 0;
    GetConsoleStringSize(first, &firstWidth, &firstHeight);
    GetConsoleStringSize(second, &secondWidth, &secondHeight);

    int x, y;
    calcAlignment(firstWidth + secondWidth,
        Q_max(firstHeight, secondHeight), x, y);

    int x0, y0, x1, y1;
    getAbsExtents(x0, y0, x1, y1);
    DrawSetTextColor((float)drawFg[0] / 255.0f, (float)drawFg[1] / 255.0f, (float)drawFg[2] / 255.0f);

    if (first[0])
        DrawConsoleString(x0 + x, y0 + y, first);
    if (second[0])
        DrawConsoleString(x0 + x + firstWidth, y0 + y, second);

    // Preserve the existing scoreboard voice/class image rendering.
    if (_image)
    {
        Color imgColor;
        getFgColor(imgColor);
        if (_useFgColorAsImageColor)
            _image->setColor(imgColor);

        int iwide, itall;
        _image->getSize(iwide, itall);
        calcAlignment(iwide, itall, x, y);
        _image->setPos(x, y);
        _image->doPaint(this);
    }

    setFgColor(oldFg[0], oldFg[1], oldFg[2], oldFg[3]);
}


'''
        source = source[:start] + new_paint + source[end:]

    if "DrawConsoleString(" not in source or "GetConsoleStringSize(first" not in source:
        raise SystemExit("Engine-font scoreboard renderer was not installed")
    path.write_text(source, encoding="utf-8")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("score_cpp", type=Path)
    parser.add_argument("score_header", type=Path)
    args = parser.parse_args()
    patch_header(args.score_header)
    patch_cpp(args.score_cpp)
    print("Applied Xash3D console-font rendering to the multiplayer VGUI scoreboard")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
