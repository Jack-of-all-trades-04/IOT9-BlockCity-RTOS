"""Build docs/BlockCity.pptx (12-slide 16:9 presentation) using pure-Python OOXML.

Zero external python-pptx dependency required — writes a standard-compliant
ECMA-376 OpenXML (.pptx) archive directly using PIL for aspect-ratio sizing.
"""

from __future__ import annotations

import zipfile
from dataclasses import dataclass
from pathlib import Path
from typing import Sequence
from xml.sax.saxutils import escape

from PIL import Image

OUTPUT_PPTX = Path("docs/BlockCity.pptx")

SLIDE_W = 12192000  # 13.333 in
SLIDE_H = 6858000   # 7.500 in
EMU_PER_IN = 914400

# Palette
NAVY = "0F172A"
NAVY_LIGHT = "1E293B"
BLUE = "0284C7"
CYAN = "38BDF8"
TEAL = "0F766E"
GREEN = "16A34A"
AMBER = "D97706"
RED = "DC2626"
PURPLE = "7C3AED"
BG_LIGHT = "F8FAFC"
WHITE = "FFFFFF"
TEXT_DARK = "0F172A"
TEXT_MUTED = "475569"
BORDER_LIGHT = "CBD5E1"


def emu(inches: float) -> int:
    return int(round(inches * EMU_PER_IN))


def xesc(text: str) -> str:
    return escape(str(text), {'"': "&quot;", "'": "&apos;"})


@dataclass
class ParaSpec:
    text: str
    size_pt: float = 11.0
    color: str = TEXT_DARK
    bold: bool = False
    italic: bool = False
    bullet: bool = False
    align: str = "l"  # l, ctr, r
    space_after_pt: float = 4.0


class SlideBuilder:
    def __init__(self, pkg: "PptxBuilder", idx: int) -> None:
        self.pkg = pkg
        self.idx = idx
        self.next_shape_id = 2
        self.shapes_xml: list[str] = []
        self.rels: list[tuple[str, str, str]] = []  # (rId, type_uri, target)
        self.bg_hex = BG_LIGHT

    def _alloc_id(self) -> int:
        sid = self.next_shape_id
        self.next_shape_id += 1
        return sid

    def _add_image_rel(self, img_path: Path) -> str:
        media_name = self.pkg.register_media(img_path)
        rid = f"rId{len(self.rels) + 1}"
        self.rels.append(
            (
                rid,
                "http://schemas.openxmlformats.org/officeDocument/2006/relationships/image",
                f"../media/{media_name}",
            )
        )
        return rid

    def set_bg(self, hex_color: str) -> None:
        self.bg_hex = hex_color

    def add_rect(
        self,
        x: float,
        y: float,
        w: float,
        h: float,
        fill_hex: str | None = WHITE,
        line_hex: str | None = None,
        line_pt: float = 1.0,
        rounded: bool = True,
    ) -> None:
        sid = self._alloc_id()
        geom = "roundRect" if rounded else "rect"
        av_lst = '<a:avLst><a:gd name="adj" fmla="val 4000"/></a:avLst>' if rounded else "<a:avLst/>"
        fill_xml = f'<a:solidFill><a:srgbClr val="{fill_hex}"/></a:solidFill>' if fill_hex else "<a:noFill/>"
        if line_hex:
            ln_w = int(round(line_pt * 12700))
            ln_xml = f'<a:ln w="{ln_w}"><a:solidFill><a:srgbClr val="{line_hex}"/></a:solidFill></a:ln>'
        else:
            ln_xml = '<a:ln><a:noFill/></a:ln>'

        self.shapes_xml.append(
            f"""
            <p:sp>
              <p:nvSpPr>
                <p:cNvPr id="{sid}" name="Rect{sid}"/>
                <p:cNvSpPr/>
                <p:nvPr/>
              </p:nvSpPr>
              <p:spPr>
                <a:xfrm>
                  <a:off x="{emu(x)}" y="{emu(y)}"/>
                  <a:ext cx="{emu(w)}" cy="{emu(h)}"/>
                </a:xfrm>
                <a:prstGeom prst="{geom}">{av_lst}</a:prstGeom>
                {fill_xml}
                {ln_xml}
              </p:spPr>
            </p:sp>"""
        )

    def add_textbox(
        self,
        x: float,
        y: float,
        w: float,
        h: float,
        paras: Sequence[ParaSpec],
        anchor: str = "t",
        pad_lr_in: float = 0.08,
        pad_tb_in: float = 0.04,
    ) -> None:
        sid = self._alloc_id()
        p_xml_list: list[str] = []
        for p in paras:
            sz = int(round(p.size_pt * 100))
            b_attr = ' b="1"' if p.bold else ' b="0"'
            i_attr = ' i="1"' if p.italic else ""
            spc = int(round(p.space_after_pt * 100))
            if p.bullet:
                ppr = (
                    f'<a:pPr algn="{p.align}" marL="190500" indent="-190500">'
                    f'<a:spcAft><a:spcPts val="{spc}"/></a:spcAft>'
                    f'<a:buChar char="•"/>'
                    f"</a:pPr>"
                )
            else:
                ppr = (
                    f'<a:pPr algn="{p.align}">'
                    f'<a:spcAft><a:spcPts val="{spc}"/></a:spcAft>'
                    f"<a:buNone/>"
                    f"</a:pPr>"
                )
            p_xml_list.append(
                f"<a:p>{ppr}"
                f'<a:r><a:rPr lang="en-US" sz="{sz}"{b_attr}{i_attr} dirty="0">'
                f'<a:solidFill><a:srgbClr val="{p.color}"/></a:solidFill>'
                f'<a:latin typeface="Calibri"/>'
                f"</a:rPr><a:t>{xesc(p.text)}</a:t></a:r>"
                f"</a:p>"
            )

        lr = emu(pad_lr_in)
        tb = emu(pad_tb_in)
        self.shapes_xml.append(
            f"""
            <p:sp>
              <p:nvSpPr>
                <p:cNvPr id="{sid}" name="TextBox{sid}"/>
                <p:cNvSpPr txBox="1"/>
                <p:nvPr/>
              </p:nvSpPr>
              <p:spPr>
                <a:xfrm>
                  <a:off x="{emu(x)}" y="{emu(y)}"/>
                  <a:ext cx="{emu(w)}" cy="{emu(h)}"/>
                </a:xfrm>
                <a:prstGeom prst="rect"><a:avLst/></a:prstGeom>
                <a:noFill/>
              </p:spPr>
              <p:txBody>
                <a:bodyPr wrap="square" anchor="{anchor}" lIns="{lr}" rIns="{lr}" tIns="{tb}" bIns="{tb}"/>
                <a:lstStyle/>
                {''.join(p_xml_list)}
              </p:txBody>
            </p:sp>"""
        )

    def add_header(self, section: str, title: str, slide_num: int, total: int = 12) -> None:
        self.set_bg(BG_LIGHT)
        # Top navy header bar + thin cyan accent
        self.add_rect(0, 0, 13.333, 0.92, fill_hex=NAVY, rounded=False)
        self.add_rect(0, 0.92, 13.333, 0.05, fill_hex=BLUE, rounded=False)
        self.add_textbox(
            0.5, 0.08, 10.5, 0.28,
            [ParaSpec(section.upper(), size_pt=9.5, color=CYAN, bold=True, space_after_pt=0)],
            pad_lr_in=0, pad_tb_in=0,
        )
        self.add_textbox(
            0.5, 0.34, 11.8, 0.50,
            [ParaSpec(title, size_pt=21.5, color=WHITE, bold=True, space_after_pt=0)],
            pad_lr_in=0, pad_tb_in=0,
        )
        # Footer
        self.add_rect(0.5, 7.12, 12.333, 0.015, fill_hex=BORDER_LIGHT, rounded=False)
        self.add_textbox(
            0.5, 7.15, 9.0, 0.26,
            [ParaSpec("BlockCity RTOS (Group IOT-9) • Department of Electrical Engineering, Universitas Indonesia", size_pt=8.5, color=TEXT_MUTED, space_after_pt=0)],
            pad_lr_in=0, pad_tb_in=0,
        )
        self.add_textbox(
            11.0, 7.15, 1.833, 0.26,
            [ParaSpec(f"{slide_num} / {total}", size_pt=9.0, color=NAVY, bold=True, align="r", space_after_pt=0)],
            pad_lr_in=0, pad_tb_in=0,
        )

    def add_card(
        self,
        x: float,
        y: float,
        w: float,
        h: float,
        title: str,
        bullets: Sequence[str],
        accent_hex: str = BLUE,
        fill_hex: str = WHITE,
        border_hex: str = BORDER_LIGHT,
        title_pt: float = 12.5,
        body_pt: float = 10.0,
        dark: bool = False,
    ) -> None:
        self.add_rect(x, y, w, h, fill_hex=fill_hex, line_hex=border_hex, line_pt=1.0, rounded=True)
        # Left accent bar
        self.add_rect(x, y + 0.08, 0.08, h - 0.16, fill_hex=accent_hex, rounded=False)
        title_color = WHITE if dark else NAVY
        body_color = "E2E8F0" if dark else TEXT_DARK
        paras = [ParaSpec(title, size_pt=title_pt, color=title_color, bold=True, space_after_pt=5)]
        for b in bullets:
            paras.append(ParaSpec(b, size_pt=body_pt, color=body_color, bullet=True, space_after_pt=3.5))
        self.add_textbox(x + 0.14, y + 0.08, w - 0.22, h - 0.14, paras, pad_lr_in=0.06, pad_tb_in=0.04)

    def add_image(
        self,
        img_path: Path,
        x: float,
        y: float,
        max_w: float,
        max_h: float,
        caption: str | None = None,
        caption_color: str = TEXT_MUTED,
        border_hex: str | None = BORDER_LIGHT,
    ) -> None:
        if not img_path.exists():
            raise FileNotFoundError(f"Missing image asset: {img_path}")
        with Image.open(img_path) as im:
            pw, ph = im.size
        cap_h = 0.26 if caption else 0.0
        avail_h = max(0.5, max_h - cap_h)
        scale = min(max_w / pw, avail_h / ph)
        draw_w = pw * scale
        draw_h = ph * scale
        ox = x + (max_w - draw_w) * 0.5
        oy = y + (avail_h - draw_h) * 0.5

        if border_hex:
            self.add_rect(ox - 0.02, oy - 0.02, draw_w + 0.04, draw_h + 0.04, fill_hex=WHITE, line_hex=border_hex, line_pt=1.0, rounded=False)

        rid = self._add_image_rel(img_path)
        sid = self._alloc_id()
        self.shapes_xml.append(
            f"""
            <p:pic>
              <p:nvPicPr>
                <p:cNvPr id="{sid}" name="{xesc(img_path.name)}"/>
                <p:cNvPicPr><a:picLocks noChangeAspect="1"/></p:cNvPicPr>
                <p:nvPr/>
              </p:nvPicPr>
              <p:blipFill>
                <a:blip r:embed="{rid}"/>
                <a:stretch><a:fillRect/></a:stretch>
              </p:blipFill>
              <p:spPr>
                <a:xfrm>
                  <a:off x="{emu(ox)}" y="{emu(oy)}"/>
                  <a:ext cx="{emu(draw_w)}" cy="{emu(draw_h)}"/>
                </a:xfrm>
                <a:prstGeom prst="rect"><a:avLst/></a:prstGeom>
              </p:spPr>
            </p:pic>"""
        )

        if caption:
            self.add_textbox(
                x, oy + draw_h + 0.03, max_w, cap_h,
                [ParaSpec(caption, size_pt=8.8, color=caption_color, italic=True, align="ctr", space_after_pt=0)],
                pad_lr_in=0.02, pad_tb_in=0.0,
            )

    def add_table(
        self,
        x: float,
        y: float,
        col_widths_in: Sequence[float],
        headers: Sequence[str],
        rows: Sequence[Sequence[str]],
        row_h_in: float = 0.34,
        header_h_in: float = 0.36,
        font_pt: float = 9.0,
        header_fill: str = NAVY,
    ) -> None:
        sid = self._alloc_id()
        total_w = sum(col_widths_in)
        total_h = header_h_in + len(rows) * row_h_in

        grid_cols = "".join(f'<a:gridCol w="{emu(cw)}"/>' for cw in col_widths_in)

        def cell_xml(txt: str, fill_hex: str, txt_hex: str, bold: bool, align: str = "l") -> str:
            sz = int(round(font_pt * 100))
            b_attr = ' b="1"' if bold else ' b="0"'
            return (
                f'<a:tc>'
                f'<a:txBody><a:bodyPr wrap="square" anchor="ctr" lIns="54000" rIns="54000" tIns="18000" bIns="18000"/><a:lstStyle/>'
                f'<a:p><a:pPr algn="{align}"><a:buNone/></a:pPr>'
                f'<a:r><a:rPr lang="en-US" sz="{sz}"{b_attr} dirty="0">'
                f'<a:solidFill><a:srgbClr val="{txt_hex}"/></a:solidFill>'
                f'<a:latin typeface="Calibri"/>'
                f"</a:rPr><a:t>{xesc(txt)}</a:t></a:r></a:p></a:txBody>"
                f'<a:tcPr anchor="ctr">'
                f'<a:lnL w="6350"><a:solidFill><a:srgbClr val="{BORDER_LIGHT}"/></a:solidFill></a:lnL>'
                f'<a:lnR w="6350"><a:solidFill><a:srgbClr val="{BORDER_LIGHT}"/></a:solidFill></a:lnR>'
                f'<a:lnT w="6350"><a:solidFill><a:srgbClr val="{BORDER_LIGHT}"/></a:solidFill></a:lnT>'
                f'<a:lnB w="6350"><a:solidFill><a:srgbClr val="{BORDER_LIGHT}"/></a:solidFill></a:lnB>'
                f'<a:solidFill><a:srgbClr val="{fill_hex}"/></a:solidFill>'
                f"</a:tcPr></a:tc>"
            )

        trs: list[str] = []
        hdr_cells = "".join(cell_xml(h, header_fill, WHITE, True) for h in headers)
        trs.append(f'<a:tr h="{emu(header_h_in)}">{hdr_cells}</a:tr>')

        for r_idx, row in enumerate(rows):
            bg = "F1F5F9" if r_idx % 2 == 1 else WHITE
            rcells = "".join(cell_xml(val, bg, TEXT_DARK, c_idx == 0) for c_idx, val in enumerate(row))
            trs.append(f'<a:tr h="{emu(row_h_in)}">{rcells}</a:tr>')

        self.shapes_xml.append(
            f"""
            <p:graphicFrame>
              <p:nvGraphicFramePr>
                <p:cNvPr id="{sid}" name="Table{sid}"/>
                <p:cNvGraphicFramePr><a:graphicFrameLocks noGrp="1"/></p:cNvGraphicFramePr>
                <p:nvPr/>
              </p:nvGraphicFramePr>
              <p:xfrm>
                <a:off x="{emu(x)}" y="{emu(y)}"/>
                <a:ext cx="{emu(total_w)}" cy="{emu(total_h)}"/>
              </p:xfrm>
              <a:graphic>
                <a:graphicData uri="http://schemas.openxmlformats.org/drawingml/2006/table">
                  <a:tbl>
                    <a:tblPr firstRow="1" bandRow="1"/>
                    <a:tblGrid>{grid_cols}</a:tblGrid>
                    {''.join(trs)}
                  </a:tbl>
                </a:graphicData>
              </a:graphic>
            </p:graphicFrame>"""
        )

    def render_xml(self) -> str:
        return (
            '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
            '<p:sld xmlns:a="http://schemas.openxmlformats.org/drawingml/2006/main" '
            'xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships" '
            'xmlns:p="http://schemas.openxmlformats.org/presentationml/2006/main">'
            "<p:cSld>"
            f'<p:bg><p:bgPr><a:solidFill><a:srgbClr val="{self.bg_hex}"/></a:solidFill><a:effectLst/></p:bgPr></p:bg>'
            "<p:spTree>"
            '<p:nvGrpSpPr><p:cNvPr id="1" name=""/><p:cNvGrpSpPr/><p:nvPr/></p:nvGrpSpPr>'
            "<p:grpSpPr><a:xfrm><a:off x=\"0\" y=\"0\"/><a:ext cx=\"0\" cy=\"0\"/>"
            '<a:chOff x="0" y="0"/><a:chExt cx="0" cy="0"/></a:xfrm></p:grpSpPr>'
            f"{''.join(self.shapes_xml)}"
            "</p:spTree>"
            "</p:cSld>"
            '<p:clrMapOvr><a:masterClrMapping/></p:clrMapOvr>'
            "</p:sld>"
        )

    def render_rels_xml(self) -> str:
        items = [
            '<Relationship Id="rId0" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/slideLayout" Target="../slideLayouts/slideLayout1.xml"/>'
        ]
        for rid, t_uri, target in self.rels:
            items.append(f'<Relationship Id="{rid}" Type="{t_uri}" Target="{xesc(target)}"/>')
        return (
            '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
            '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
            f"{''.join(items)}"
            "</Relationships>"
        )


class PptxBuilder:
    def __init__(self) -> None:
        self.slides: list[SlideBuilder] = []
        self.media_map: dict[Path, str] = {}
        self.media_files: list[tuple[str, Path]] = []

    def add_slide(self) -> SlideBuilder:
        sb = SlideBuilder(self, len(self.slides) + 1)
        self.slides.append(sb)
        return sb

    def register_media(self, src_path: Path) -> str:
        resolved = src_path.resolve()
        if resolved in self.media_map:
            return self.media_map[resolved]
        ext = src_path.suffix.lower()
        if ext == ".jpg":
            ext = ".jpeg"
        name = f"image{len(self.media_files) + 1}{ext}"
        self.media_map[resolved] = name
        self.media_files.append((name, src_path))
        return name

    def write(self, out_path: Path) -> None:
        out_path.parent.mkdir(parents=True, exist_ok=True)
        with zipfile.ZipFile(out_path, "w", compression=zipfile.ZIP_DEFLATED) as zf:
            # 1. [Content_Types].xml
            slide_overrides = "".join(
                f'<Override PartName="/ppt/slides/slide{s.idx}.xml" '
                'ContentType="application/vnd.openxmlformats-officedocument.presentationml.slide+xml"/>'
                for s in self.slides
            )
            content_types = (
                '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
                '<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">'
                '<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>'
                '<Default Extension="xml" ContentType="application/xml"/>'
                '<Default Extension="png" ContentType="image/png"/>'
                '<Default Extension="jpeg" ContentType="image/jpeg"/>'
                '<Override PartName="/ppt/presentation.xml" ContentType="application/vnd.openxmlformats-officedocument.presentationml.presentation.main+xml"/>'
                '<Override PartName="/ppt/slideMasters/slideMaster1.xml" ContentType="application/vnd.openxmlformats-officedocument.presentationml.slideMaster+xml"/>'
                '<Override PartName="/ppt/slideLayouts/slideLayout1.xml" ContentType="application/vnd.openxmlformats-officedocument.presentationml.slideLayout+xml"/>'
                '<Override PartName="/ppt/theme/theme1.xml" ContentType="application/vnd.openxmlformats-officedocument.theme+xml"/>'
                f"{slide_overrides}"
                '<Override PartName="/docProps/core.xml" ContentType="application/vnd.openxmlformats-package.core-properties+xml"/>'
                '<Override PartName="/docProps/app.xml" ContentType="application/vnd.openxmlformats-officedocument.extended-properties+xml"/>'
                "</Types>"
            )
            zf.writestr("[Content_Types].xml", content_types)

            # 2. _rels/.rels
            zf.writestr(
                "_rels/.rels",
                '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
                '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
                '<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument" Target="ppt/presentation.xml"/>'
                '<Relationship Id="rId2" Type="http://schemas.openxmlformats.org/package/2006/relationships/metadata/core-properties" Target="docProps/core.xml"/>'
                '<Relationship Id="rId3" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/extended-properties" Target="docProps/app.xml"/>'
                "</Relationships>",
            )

            # 3. docProps
            zf.writestr(
                "docProps/core.xml",
                '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
                '<cp:coreProperties xmlns:cp="http://schemas.openxmlformats.org/package/2006/metadata/core-properties" '
                'xmlns:dc="http://purl.org/dc/elements/1.1/" xmlns:dcterms="http://purl.org/dc/terms/" '
                'xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance">'
                "<dc:title>BlockCity RTOS Final Project Presentation</dc:title>"
                "<dc:creator>Group IOT-9 (Universitas Indonesia)</dc:creator>"
                "<cp:lastModifiedBy>Group IOT-9</cp:lastModifiedBy>"
                "</cp:coreProperties>",
            )
            zf.writestr(
                "docProps/app.xml",
                '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
                '<Properties xmlns="http://schemas.openxmlformats.org/officeDocument/2006/extended-properties">'
                "<Application>BlockCity RTOS Generator</Application>"
                f"<Slides>{len(self.slides)}</Slides>"
                "</Properties>",
            )

            # 4. ppt/presentation.xml + rels
            sld_ids = "".join(
                f'<p:sldId id="{256 + i}" r:id="rId{i + 3}"/>'
                for i in range(len(self.slides))
            )
            zf.writestr(
                "ppt/presentation.xml",
                '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
                '<p:presentation xmlns:a="http://schemas.openxmlformats.org/drawingml/2006/main" '
                'xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships" '
                'xmlns:p="http://schemas.openxmlformats.org/presentationml/2006/main">'
                '<p:sldMasterIdLst><p:sldMasterId id="2147483648" r:id="rId1"/></p:sldMasterIdLst>'
                f"<p:sldIdLst>{sld_ids}</p:sldIdLst>"
                f'<p:sldSz cx="{SLIDE_W}" cy="{SLIDE_H}"/>'
                '<p:notesSz cx="6858000" cy="9144000"/>'
                "</p:presentation>",
            )
            pres_rels = [
                '<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/slideMaster" Target="slideMasters/slideMaster1.xml"/>',
                '<Relationship Id="rId2" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/theme" Target="theme/theme1.xml"/>',
            ] + [
                f'<Relationship Id="rId{i + 3}" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/slide" Target="slides/slide{s.idx}.xml"/>'
                for i, s in enumerate(self.slides)
            ]
            zf.writestr(
                "ppt/_rels/presentation.xml.rels",
                '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
                '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
                f"{''.join(pres_rels)}"
                "</Relationships>",
            )

            # 5. Theme, SlideMaster, SlideLayout
            zf.writestr(
                "ppt/theme/theme1.xml",
                '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
                '<a:theme xmlns:a="http://schemas.openxmlformats.org/drawingml/2006/main" name="BlockCityTheme">'
                "<a:themeElements>"
                '<a:clrScheme name="BlockCity">'
                '<a:dk1><a:srgbClr val="0F172A"/></a:dk1><a:lt1><a:srgbClr val="FFFFFF"/></a:lt1>'
                '<a:dk2><a:srgbClr val="1E293B"/></a:dk2><a:lt2><a:srgbClr val="F8FAFC"/></a:lt2>'
                '<a:accent1><a:srgbClr val="0284C7"/></a:accent1><a:accent2><a:srgbClr val="0F766E"/></a:accent2>'
                '<a:accent3><a:srgbClr val="16A34A"/></a:accent3><a:accent4><a:srgbClr val="D97706"/></a:accent4>'
                '<a:accent5><a:srgbClr val="7C3AED"/></a:accent5><a:accent6><a:srgbClr val="DC2626"/></a:accent6>'
                '<a:hlink><a:srgbClr val="0284C7"/></a:hlink><a:folHlink><a:srgbClr val="7C3AED"/></a:folHlink>'
                "</a:clrScheme>"
                '<a:fontScheme name="Calibri"><a:majorFont><a:latin typeface="Calibri"/><a:ea typeface=""/><a:cs typeface=""/></a:majorFont>'
                '<a:minorFont><a:latin typeface="Calibri"/><a:ea typeface=""/><a:cs typeface=""/></a:minorFont></a:fontScheme>'
                '<a:fmtScheme name="Clean"><a:fillStyleLst><a:solidFill><a:schemeClr val="phClr"/></a:solidFill>'
                '<a:solidFill><a:schemeClr val="phClr"/></a:solidFill><a:solidFill><a:schemeClr val="phClr"/></a:solidFill></a:fillStyleLst>'
                '<a:lnStyleLst><a:ln w="9525"><a:solidFill><a:schemeClr val="phClr"/></a:solidFill></a:ln>'
                '<a:ln w="25400"><a:solidFill><a:schemeClr val="phClr"/></a:solidFill></a:ln>'
                '<a:ln w="38100"><a:solidFill><a:schemeClr val="phClr"/></a:solidFill></a:ln></a:lnStyleLst>'
                '<a:effectStyleLst><a:effectStyle><a:effectLst/></a:effectStyle><a:effectStyle><a:effectLst/></a:effectStyle><a:effectStyle><a:effectLst/></a:effectStyle></a:effectStyleLst>'
                '<a:bgFillStyleLst><a:solidFill><a:schemeClr val="phClr"/></a:solidFill><a:solidFill><a:schemeClr val="phClr"/></a:solidFill><a:solidFill><a:schemeClr val="phClr"/></a:solidFill></a:bgFillStyleLst>'
                "</a:fmtScheme></a:themeElements></a:theme>",
            )

            zf.writestr(
                "ppt/slideMasters/slideMaster1.xml",
                '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
                '<p:sldMaster xmlns:a="http://schemas.openxmlformats.org/drawingml/2006/main" '
                'xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships" '
                'xmlns:p="http://schemas.openxmlformats.org/presentationml/2006/main">'
                '<p:cSld><p:spTree><p:nvGrpSpPr><p:cNvPr id="1" name=""/><p:cNvGrpSpPr/><p:nvPr/></p:nvGrpSpPr>'
                '<p:grpSpPr><a:xfrm><a:off x="0" y="0"/><a:ext cx="0" cy="0"/><a:chOff x="0" y="0"/><a:chExt cx="0" cy="0"/></a:xfrm></p:grpSpPr>'
                '</p:spTree></p:cSld>'
                '<p:clrMap bg1="lt1" tx1="dk1" bg2="lt2" tx2="dk2" accent1="accent1" accent2="accent2" '
                'accent3="accent3" accent4="accent4" accent5="accent5" accent6="accent6" hlink="hlink" folHlink="folHlink"/>'
                '<p:sldLayoutIdLst><p:sldLayoutId id="2147483649" r:id="rId1"/></p:sldLayoutIdLst>'
                "</p:sldMaster>",
            )
            zf.writestr(
                "ppt/slideMasters/_rels/slideMaster1.xml.rels",
                '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
                '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
                '<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/slideLayout" Target="../slideLayouts/slideLayout1.xml"/>'
                '<Relationship Id="rId2" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/theme" Target="../theme/theme1.xml"/>'
                "</Relationships>",
            )
            zf.writestr(
                "ppt/slideLayouts/slideLayout1.xml",
                '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
                '<p:sldLayout xmlns:a="http://schemas.openxmlformats.org/drawingml/2006/main" '
                'xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships" '
                'xmlns:p="http://schemas.openxmlformats.org/presentationml/2006/main" type="blank" preserve="1">'
                '<p:cSld name="Blank"><p:spTree><p:nvGrpSpPr><p:cNvPr id="1" name=""/><p:cNvGrpSpPr/><p:nvPr/></p:nvGrpSpPr>'
                '<p:grpSpPr><a:xfrm><a:off x="0" y="0"/><a:ext cx="0" cy="0"/><a:chOff x="0" y="0"/><a:chExt cx="0" cy="0"/></a:xfrm></p:grpSpPr>'
                '</p:spTree></p:cSld><p:clrMapOvr><a:masterClrMapping/></p:clrMapOvr></p:sldLayout>',
            )
            zf.writestr(
                "ppt/slideLayouts/_rels/slideLayout1.xml.rels",
                '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
                '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
                '<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/slideMaster" Target="../slideMasters/slideMaster1.xml"/>'
                "</Relationships>",
            )

            # 6. Slides + Media
            for s in self.slides:
                zf.writestr(f"ppt/slides/slide{s.idx}.xml", s.render_xml())
                zf.writestr(f"ppt/slides/_rels/slide{s.idx}.xml.rels", s.render_rels_xml())

            for name, src_path in self.media_files:
                zf.write(src_path, f"ppt/media/{name}")


def build_deck() -> None:
    FIG = Path("docs/figures")
    PHO = FIG / "photos"
    PPT = FIG / "pptx"

    pkg = PptxBuilder()

    # ------------------------------------------------------------------
    # SLIDE 1: Dark Title Slide
    # ------------------------------------------------------------------
    s1 = pkg.add_slide()
    s1.set_bg(NAVY)
    s1.add_rect(0, 0, 0.22, 7.5, fill_hex=BLUE, rounded=False)
    s1.add_rect(0.65, 0.65, 4.9, 0.36, fill_hex=NAVY_LIGHT, line_hex=CYAN, line_pt=1.0)
    s1.add_textbox(
        0.75, 0.70, 4.7, 0.26,
        [ParaSpec("GROUP IOT-9 • UNIVERSITAS INDONESIA • DEC 2026", size_pt=10.5, color=CYAN, bold=True, space_after_pt=0)],
        pad_lr_in=0, pad_tb_in=0,
    )
    s1.add_textbox(
        0.65, 1.25, 7.2, 2.25,
        [
            ParaSpec("BlockCity RTOS", size_pt=40, color=WHITE, bold=True, space_after_pt=6),
            ParaSpec("A Tangible Smart City Simulation Using ESP-MESH, Edge Vision, and Node-RED 3D Twin", size_pt=18.5, color="E2E8F0", bold=False, space_after_pt=10),
            ParaSpec("Real-Time Systems & Internet of Things Final Project — Department of Electrical Engineering", size_pt=11.5, color="94A3B8", space_after_pt=0),
        ],
        pad_lr_in=0, pad_tb_in=0,
    )
    badges = [
        ("3x ESP32 Nodes", "Master + Mesh + CAM", BLUE),
        ("10 / 10 Modules", "Full RTOS & IoT Stack", TEAL),
        ("FOMO v3 (93.7% R)", "160x160 int8 • 0 Err", GREEN),
        ("7 / 7 Unit Tests", "Real + Virtual Fusion", PURPLE),
    ]
    for i, (b_title, b_sub, b_col) in enumerate(badges):
        bx = 0.65 + (i % 2) * 3.55
        by = 3.72 + (i // 2) * 1.02
        s1.add_rect(bx, by, 3.35, 0.84, fill_hex=NAVY_LIGHT, line_hex=b_col, line_pt=1.5)
        s1.add_textbox(
            bx + 0.14, by + 0.10, 3.05, 0.66,
            [
                ParaSpec(b_title, size_pt=14, color=WHITE, bold=True, space_after_pt=2),
                ParaSpec(b_sub, size_pt=10, color=CYAN, space_after_pt=0),
            ],
            pad_lr_in=0, pad_tb_in=0,
        )
    s1.add_textbox(
        0.65, 6.05, 7.2, 0.9,
        [
            ParaSpec("GitHub: github.com/Jack-of-all-trades-04/IOT9-BlockCity-RTOS", size_pt=11, color=CYAN, bold=True, space_after_pt=4),
            ParaSpec("Team Members: [Group Member 1..4] — Group IOT-9", size_pt=10.5, color="CBD5E1", space_after_pt=0),
        ],
        pad_lr_in=0, pad_tb_in=0,
    )
    s1.add_rect(8.05, 0.85, 4.75, 5.85, fill_hex=NAVY_LIGHT, line_hex=BLUE, line_pt=1.5)
    s1.add_image(PHO / "Foto_Sisi_Atas.jpeg", 8.20, 1.02, 4.45, 5.45, caption="22x23 LEGO Baseplate, Overhead ESP32-CAM Rig & Sensors", caption_color="CBD5E1", border_hex=CYAN)

    # ------------------------------------------------------------------
    # SLIDE 2: Problem Statement & Proposed Solution
    # ------------------------------------------------------------------
    s2 = pkg.add_slide()
    s2.add_header("Chapter 1 • Motivation & System Concept", "Problem Statement & Physical-Digital Twin Solution", 2)
    s2.add_card(
        0.5, 1.22, 6.15, 2.75,
        "Engineering Problems Addressed",
        [
            "Single-core student IoT prototypes rely on blocking loops with no deterministic FreeRTOS concurrency or expandable mesh territory.",
            "Hardware lessons: motorized LEGO placement stalls under brick clutch friction; LDRs & bright external sun LEDs originally caused optical glare.",
            "Running Wi-Fi, ESP-MESH, HTTP, HTTPS TLS (Supabase), and BLE simultaneously causes lwIP core-lock boot crashes, OOM, and ADC2 conflicts.",
        ],
        accent_hex=RED, title_pt=13.5, body_pt=10.2,
    )
    s2.add_card(
        0.5, 4.15, 6.15, 2.75,
        "Proposed Solution: BlockCity RTOS v2",
        [
            "Tangible 22x23 LEGO baseplate split into Land A (rows 0..11) and unlockable Land B (rows 12..22, Rp 1,500 over ESP-MESH).",
            "Overhead ESP32-CAM verifies 7 free-placed LEGO building classes with 160x160 int8 Edge Impulse FOMO & 22x23 board mapping.",
            "Real DHT11 + MQ-02 (ADC1 GPIO34) sensors fuse 50/50 with virtual building offsets into a Three.js 3D Twin & Dashboard 2.0 on Node-RED.",
        ],
        accent_hex=GREEN, title_pt=13.5, body_pt=10.2,
    )
    s2.add_rect(6.85, 1.22, 5.95, 5.68, fill_hex=WHITE, line_hex=BORDER_LIGHT)
    s2.add_image(PHO / "Buildings_Type_Overhead.jpeg", 7.05, 1.35, 5.55, 2.65, caption="7 Physical LEGO Classes Overhead (Rumah, PLTN, Sungai, Hutan, Pabrik, Gedung, Patung)")
    s2.add_image(PHO / "Size_Each_Building_In_Grid.png", 7.05, 4.15, 5.55, 2.62, caption="22x23 Grid Footprint Specification Mapped by board_mapper.h")

    # ------------------------------------------------------------------
    # SLIDE 3: Hardware Architecture & Wiring Schematic
    # ------------------------------------------------------------------
    s3 = pkg.add_slide()
    s3.add_header("Chapter 2.1 • Hardware Design", "Three-Node Hardware Architecture & Symmetric Pinout", 3)
    s3.add_image(FIG / "fig2_hardware_schematic.png", 0.5, 1.18, 7.95, 5.75, caption="System Block Diagram: ESP32-1 Master, ESP32-2 Mesh Leaf, ESP32-CAM & Node-RED/Supabase")
    s3.add_card(
        8.62, 1.18, 4.20, 1.32,
        "Symmetric Land A & B Sensors",
        [
            "DHT11 Temp & Hum on GPIO21 (3.3V, INPUT_PULLUP).",
            "MQ-02 Gas AO (5V) -> 1kOhm+2kOhm divider -> GPIO34 (ADC1_CH6, <=3.33V).",
        ],
        accent_hex=GREEN, title_pt=11.5, body_pt=9.3,
    )
    s3.add_card(
        8.62, 2.62, 4.20, 1.32,
        "24-Hour PWM Sun LEDs (Enabled)",
        [
            "Day Blue/White (GPIO25, cap 55/255) & Night Orange (GPIO26, 255/255).",
            "Boot self-test verifies wiring; ESP-MESH CMD_SYNC_TIME syncs Land B.",
        ],
        accent_hex=AMBER, title_pt=11.5, body_pt=9.3,
    )
    s3.add_card(
        8.62, 4.06, 4.20, 1.38,
        "ESP32-CAM Overhead (OV2640)",
        [
            "Mounted ~40cm over board; 10 MHz XCLK, PWDN reset, brownout guard.",
            "GPIO4 Soft Fill on LEDC Ch 7 (duty 12 default) + 17 dBm Wi-Fi TX.",
        ],
        accent_hex=PURPLE, title_pt=11.5, body_pt=9.3,
    )
    s3.add_card(
        8.62, 5.56, 4.20, 1.36,
        "Power & Zero-Config Discovery",
        [
            "MB102 5V/3.3V rail + USB 5V; common ground across all nodes.",
            "ESP32-1 broadcasts UDP 4210 & mDNS blockcity.local -> auto IP tracking.",
        ],
        accent_hex=BLUE, title_pt=11.5, body_pt=9.3,
    )

    # ------------------------------------------------------------------
    # SLIDE 4: Physical Prototype Photo Gallery
    # ------------------------------------------------------------------
    s4 = pkg.add_slide()
    s4.add_header("Appendix B • Hardware Construction", "Assembled Physical Prototype Gallery (5 Enclosure Views)", 4)
    # Top row (3 photos), Bottom row (2 photos + summary card)
    photos_top = [
        (PHO / "Foto_Sisi_Atas.jpeg", "Top View: 22x23 Grid & Overhead CAM"),
        (PHO / "Foto_Sisi_Depan.jpeg", "Front View: Land A DHT11 + MQ-02"),
        (PHO / "Foto_Sisi_Belakang.jpeg", "Rear View: Land B Symmetrical Sensors"),
    ]
    for i, (pp, cap) in enumerate(photos_top):
        px = 0.5 + i * 4.18
        s4.add_rect(px, 1.15, 3.98, 2.82, fill_hex=WHITE, line_hex=BORDER_LIGHT)
        s4.add_image(pp, px + 0.12, 1.25, 3.74, 2.62, caption=cap, border_hex=None)

    s4.add_rect(0.5, 4.12, 3.98, 2.82, fill_hex=WHITE, line_hex=BORDER_LIGHT)
    s4.add_image(PHO / "Foto_Sisi_Kanan.jpeg", 0.62, 4.22, 3.74, 2.62, caption="Right View: ESP32-1 Master, MB102 & Divider", border_hex=None)

    s4.add_rect(4.68, 4.12, 3.98, 2.82, fill_hex=WHITE, line_hex=BORDER_LIGHT)
    s4.add_image(PHO / "Foto_Sisi_Kiri.jpeg", 4.80, 4.22, 3.74, 2.62, caption="Left View: ESP32-2 Expansion & Routing", border_hex=None)

    s4.add_card(
        8.86, 4.12, 3.97, 2.82,
        "Enclosure Highlights",
        [
            "COM6 (ESP32-1 Land A Master) + COM3 (ESP32-2 Land B) + COM12 (ESP32-CAM).",
            "Overhead ~40 cm mount covers full 22x23 dual-zone LEGO baseplate.",
            "ADC1-only GPIO34 keeps MQ-02 clean during active Wi-Fi + ESP-MESH TX.",
            "Perimeter 24h Day/Night LED strips + wake pushbutton (GPIO33).",
        ],
        accent_hex=BLUE, title_pt=12.5, body_pt=9.8,
    )

    # ------------------------------------------------------------------
    # SLIDE 5: FreeRTOS SMP & 10/10 Syllabus Coverage
    # ------------------------------------------------------------------
    s5 = pkg.add_slide()
    s5.add_header("Chapter 2.2 • Embedded Software Architecture", "FreeRTOS Dual-Core SMP & 10/10 Practicum Syllabus Coverage", 5)
    s5.add_image(FIG / "fig3_software_flowchart.png", 0.45, 1.18, 6.75, 5.75, caption="ESP32-1 Dual-Core Pinning, Queues/Mutexes & End-to-End Operational Loop")
    mod_rows = [
        ["1. SMP Dual-Core", "Core 0: NetMesh, HttpApi, Supabase | Core 1: Engine, SensorA, BLE"],
        ["2. Task Priorities", "Mesh/HTTP (3) > CityEngine/Sensors (2) > Supabase/NimBLE (1)"],
        ["3. Memory/Queues", "visionQueue(8), meshRx/Tx(8), supabase(4) + PSRAM buffers"],
        ["4. Sync & Mutex", "cityMutex (200ms) + radioHeapMutex (NimBLE <-> TLS)"],
        ["5. Sw Timers", "Dynamic HourTick (xTimerChangePeriod: 60s / 10s / 5s)"],
        ["6. BLE Proximity", "NimBLE scan for 'MayorPhone' (RSSI > -75 dBm -> +10% tax)"],
        ["7. Wi-Fi & HTTP/S", "CORS :8080 REST + HTTPS PostgREST + UDP 4210 / mDNS"],
        ["8. Power Mgmt", "ESP32-2 CPU 80 MHz locked standby -> 240 MHz unlocked"],
        ["9. IoT Platform", "Node-RED Three.js 3D (/blockcity) + Dashboard 2.0"],
        ["10. ESP-MESH", "AlteriomPainlessMesh BlockCityMesh:5555 (Ch 0 auto-detect)"],
    ]
    s5.add_table(7.32, 1.22, [1.58, 3.95], ["Module", "Implementation in BlockCity RTOS"], mod_rows, row_h_in=0.51, header_h_in=0.38, font_pt=8.7)

    # ------------------------------------------------------------------
    # SLIDE 6: 7-Building Ruleset & Real+Virtual Fusion
    # ------------------------------------------------------------------
    s6 = pkg.add_slide()
    s6.add_header("System Rules & Sensor Fusion", "7-Building Economy & Real + Virtual Environmental Averaging", 6)
    bldg_rows = [
        ["Rumah", "2x2", "Rp 200", "+10 MaxPop, +5 in, +1/d, -1E, +1C V"],
        ["PLTN", "2x2", "Rp 300", "+10E/hr (-40% if extreme climate), +2C V"],
        ["Sungai", "4x2", "Rp 100", "-2 Pol/hr, +3 Hap/hr, -4C V, +6% H"],
        ["Hutan", "2x1", "Rp 100", "-4 Pol/hr, +1 Hap/hr, -5C V, +8% H"],
        ["Pabrik", "4x2", "Rp 300", ">=10 Pop | +Rp100, -5E, +5P, +6C V"],
        ["Gedung", "4x2", "Rp 1,000", "+50 MaxPop, +Rp50, -10E, +2C V"],
        ["Patung M.", "8x2", "Rp 5,000", ">=50 Pop | +20 Happiness/hr"],
    ]
    s6.add_table(0.5, 1.22, [1.15, 0.58, 0.85, 3.22], ["Class", "Grid", "Cost", "Hourly / Climate Effect"], bldg_rows, row_h_in=0.40, header_h_in=0.36, font_pt=8.5)
    s6.add_card(
        0.5, 4.52, 5.80, 2.38,
        "Per-Land Averaged Fusion & Penalties (city_logic.h)",
        [
            "Fused = (Real Sensor + Virtual Adjusted) / 2 separately for Land A & Land B.",
            "Sungai (-4C V) & Hutan (-5C V) noticeably cool fused temp & add humidity.",
            "Starter Rp 1,000 | Land B unlock Rp 1,500 | Sell active = 50% refund.",
            "Penalties: Blackout (-50% Rp, -5 Hap), Anarchy (<30% Hap), >=3 Events/mo.",
        ],
        accent_hex=BLUE, title_pt=11.5, body_pt=9.2,
    )
    s6.add_image(PPT / "hybrid_cooling_chart.png", 6.48, 1.25, 6.35, 5.60, caption="Left: Averaged Real+Virtual Cooling (Sungai & Hutan) | Right: 7-Building Balance")

    # ------------------------------------------------------------------
    # SLIDE 7: Edge Impulse FOMO v3 Vision Pipeline
    # ------------------------------------------------------------------
    s7 = pkg.add_slide()
    s7.add_header("Edge Computer Vision", "7-Class Edge Impulse FOMO (v3) on ESP32-CAM", 7)
    s7.add_image(PPT / "per_class_fomo_v3.png", 0.5, 1.22, 7.80, 4.25, caption="FOMO v3 (160x160 int8, 84 Train / 20 Test): 90%-100% Per-Class Recall, 0 Cross-Class Errors")
    s7.add_card(
        0.5, 5.62, 7.80, 1.32,
        "On-Device OV2640 -> Grid Pipeline (src/esp32_cam/)",
        [
            "PSRAM 240x240 JPEG decode -> bilinear resize 160x160 RGB888 -> BGR-to-RGB swap in eiGetFeatureData().",
            "board_mapper.h maps normalized centroids -> 22x23 (gx, gy), deduplicates (+/- 2 studs), POSTs JSON (~6.5s).",
        ],
        accent_hex=TEAL, title_pt=11.5, body_pt=9.4,
    )
    s7.add_rect(8.50, 1.22, 4.32, 5.72, fill_hex=WHITE, line_hex=BORDER_LIGHT)
    s7.add_image(PPT / "cam_sample_7class.jpg", 8.70, 1.36, 3.92, 3.60, caption="240x240 Overhead OV2640 Training Frame", border_hex=BLUE)
    s7.add_textbox(
        8.68, 5.10, 3.96, 1.72,
        [
            ParaSpec("Deployed Vision Configuration", size_pt=12, color=NAVY, bold=True, space_after_pt=4),
            ParaSpec("Threshold: 0.42 | Two-Frame Filter: OFF (fast)", size_pt=9.5, color=TEXT_DARK, bullet=True, space_after_pt=3),
            ParaSpec("GPIO4 LEDC Ch 7 soft fill (12/255) + web slider", size_pt=9.5, color=TEXT_DARK, bullet=True, space_after_pt=3),
            ParaSpec("HTTP /capture.jpg, /detections, /inject, /flash", size_pt=9.5, color=TEXT_DARK, bullet=True, space_after_pt=0),
        ],
        pad_lr_in=0.04, pad_tb_in=0.02,
    )

    # ------------------------------------------------------------------
    # SLIDE 8: Node-RED UI Screenshots (3D Twin, Dashboard 2.0, Flow)
    # ------------------------------------------------------------------
    s8 = pkg.add_slide()
    s8.add_header("Chapter 2.3 • Visualization & Cloud Bridge", "Node-RED Three.js 3D Web Twin & Dashboard 2.0 (Live Captures)", 8)
    s8.add_image(PPT / "screen_blockcity_ui.png", 0.5, 1.15, 6.25, 3.72, caption="Three.js Interactive 3D City (/blockcity) — 22x23 Grid, Permits & Real/Virtual Sensor HUD")
    s8.add_image(PPT / "screen_dashboard.png", 6.95, 1.15, 5.88, 3.72, caption="Node-RED Dashboard 2.0 (/dashboard) — Separated Radial Gauges (Temp/Hum) & MQ-02")
    s8.add_image(PPT / "screen_nodered_flow.png", 0.5, 4.98, 6.25, 1.98, caption="Node-RED Bridge Flow (39 Nodes): UDP 4210 Auto-Discovery, 1.0s REST Poll & WebSocket")
    s8.add_card(
        6.95, 5.02, 5.88, 1.92,
        "Platform & Supabase Cloud Capabilities",
        [
            "Bi-directional control: Permit BUY/SELL/UNLOCK_B/SPEED/EVENT -> /ws/city.",
            "Seamless offline simulator fallback if ESP32-1 disconnects from Wi-Fi.",
            "Supabase PostgreSQL logs city_telemetry (real+fused) & building_events via TLS.",
            "MQ-02 12-bit scale guide (Clean 0-599 / Mod 600+ / High 1200+ / Danger 2500+).",
        ],
        accent_hex=BLUE, title_pt=11.5, body_pt=9.1,
    )

    # ------------------------------------------------------------------
    # SLIDE 9: Testing Results & Benchmarks
    # ------------------------------------------------------------------
    s9 = pkg.add_slide()
    s9.add_header("Chapter 3 • Testing & Evaluation", "Verified Firmware Footprint, FOMO Progression & Integration Checks", 9)
    s9.add_image(FIG / "fig4_testing_results.png", 0.48, 1.20, 7.10, 4.10, caption="FOMO int8 Progression (v1 -> v2 -> v3) and Compiled Memory Footprint (huge_app.csv)")
    fw_rows = [
        ["block_a (NimBLE+LEDs)", "67,100 B (20.5%)", "2,217,846 B (70.5%)", "PASS"],
        ["block_b (Mesh Leaf)", "52,600 B (16.1%)", "1,641,438 B (52.2%)", "PASS (COM3)"],
        ["esp32_cam (FOMO v3)", "71,704 B (21.9%)", "1,510,481 B (48.0%)", "PASS (OV2640)"],
    ]
    s9.add_table(7.72, 1.22, [1.58, 1.22, 1.48, 0.85], ["Target", "DRAM (320KB)", "Flash (3.0MB)", "Status"], fw_rows, row_h_in=0.45, header_h_in=0.38, font_pt=8.4)
    s9.add_card(
        7.72, 3.12, 5.13, 3.78,
        "End-to-End Verification Scorecard",
        [
            "Host C++17 Unit Tests (test_city_logic.cpp): 7 / 7 PASS (economy, climate, 22x23 mapper, Real+Virtual cooling).",
            "PR #1 NimBLE switch trimmed block_a Flash by >10% & freed ~50 KB heap for TLS.",
            "Live ESP32-1 REST (:8080): HTTP 200, blockBOnline=true over BlockCityMesh Ch 1.",
            "Live ESP32-CAM (/detections): ~6.5 s compute, multi-class boxes mapped to 22x23.",
            "Node-RED (:1880) & Supabase PostgREST: HTTP 200 telemetry rows verified (row id 50).",
        ],
        accent_hex=GREEN, title_pt=11.5, body_pt=9.2,
    )
    s9.add_card(
        0.48, 5.48, 7.10, 1.42,
        "Key Quantitative Takeaway",
        [
            "v3 (160x160) outperformed v2 (96x96) on recall (+8.8 pts to 93.7%), fixing low-res Pabrik/Sungai drops with 0 cross-class errors.",
            "All 3 ESP32 MCUs stay safely below 22% static DRAM, reserving headroom for lwIP sockets, TLS & camera frames.",
        ],
        accent_hex=TEAL, title_pt=11.2, body_pt=9.1,
    )

    # ------------------------------------------------------------------
    # SLIDE 10: Engineering Challenges & Solutions
    # ------------------------------------------------------------------
    s10 = pkg.add_slide()
    s10.add_header("Chapter 3.3 • Troubleshooting & Optimization", "Six Critical Embedded Integration Challenges Solved", 10)
    challenges = [
        ("1. lwIP Core-Lock Boot Panic", ["xQueueSemaphoreTake asserted on boot when HTTP/BLE started before mesh.init().", "Solved via netStackReady gate synchronizing Core 0 & Core 1 startup."], RED),
        ("2. Bluedroid + TLS OOM Crash", ["Stock BLE exhausted DRAM alongside Wi-Fi AP/STA and mbedTLS (~40 KB).", "Switched to NimBLE-Arduino + radioHeapMutex so BLE & TLS take turns cleanly."], AMBER),
        ("3. ESP32-2 Mesh Scan Lockup", ["WIFI_PS_MAX_MODEM broke WiFi.scanNetworks in AP+STA mode; Ch 1 drifted.", "Used Ch 0 auto-detect + WIFI_PS_NONE + CPU 80/240 MHz scaling (Module 8)."], BLUE),
        ("4. DHCP IP Drift Across Hotspots", ["Changing phone/laptop hotspots invalidated hardcoded ESP32-1 IP in CAM/Node-RED.", "Added UDP port 4210 broadcast + blockcity.local mDNS auto-discovery."], TEAL),
        ("5. ESP32-CAM-MB Silent Monitor", ["Holding RTS/DTR held EN in reset; high TX power caused USB brownout loops.", "Set monitor_rts/dtr=0 globally, 10 MHz XCLK, brownout guard, LEDC Ch 7."], PURPLE),
        ("6. Supabase 401/403 & Sensor Glare", ["sb_publishable_* keys failed Bearer JWT parsing and lacked table GRANTs.", "Used apikey-only header + SQL GRANTs; capped camera flash & daytime LEDs."], GREEN),
    ]
    for idx, (c_title, c_buls, c_col) in enumerate(challenges):
        col = idx % 3
        row = idx // 3
        cx = 0.5 + col * 4.18
        cy = 1.22 + row * 2.86
        s10.add_card(cx, cy, 3.98, 2.66, c_title, c_buls, accent_hex=c_col, title_pt=12.0, body_pt=9.6)

    # ------------------------------------------------------------------
    # SLIDE 11: Timeline, Milestones & Team Roles
    # ------------------------------------------------------------------
    s11 = pkg.add_slide()
    s11.add_header("Chapter 1 • Project Management", "Timeline, Milestones & Group IOT-9 Responsibilities", 11)
    s11.add_image(FIG / "fig1_gantt_chart.png", 0.5, 1.20, 6.75, 4.15, caption="Project Execution Timeline (Nov 23 - Dec 6, 2026)")
    s11.add_card(
        0.5, 5.50, 6.75, 1.40,
        "Repository & Course Rubric Compliance",
        [
            "Public GitHub IOT9-BlockCity-RTOS (branch main, regular non-force-pushed commits).",
            "Delivers full PlatformIO firmware, unit tests, schema.sql, Node-RED flows, .docx/.pdf & BlockCity.pptx.",
        ],
        accent_hex=BLUE, title_pt=11.5, body_pt=9.2,
    )
    role_rows = [
        ["Project Lead & ESP32-1 RTOS", "FreeRTOS SMP, PR #1 NimBLE, city_logic.h, NVS", "[Member 1]"],
        ["ESP-MESH & Land B HW", "ESP32-2 Power Mgmt, Mesh auto-ch, Land B sensors", "[Member 2]"],
        ["ESP32-CAM & FOMO AI", "Overhead rig, 86+ captures, FOMO v1-v3 & mapper", "[Member 3]"],
        ["Node-RED 3D, DB & Docs", "Three.js 3D Twin, Dashboard 2.0, Supabase & Report", "[Member 4]"],
        ["Shared QA & Demo", "Live bench integration, video/photos & Git commits", "Group IOT-9"],
    ]
    s11.add_table(7.42, 1.25, [1.75, 2.50, 1.15], ["Role", "Responsibilities", "Assignee"], role_rows, row_h_in=0.72, header_h_in=0.40, font_pt=9.0)

    # ------------------------------------------------------------------
    # SLIDE 12: Conclusion, Future Work & Q&A
    # ------------------------------------------------------------------
    s12 = pkg.add_slide()
    s12.set_bg(NAVY)
    s12.add_rect(0, 0, 13.333, 0.14, fill_hex=BLUE, rounded=False)
    s12.add_textbox(
        0.75, 0.55, 11.8, 1.1,
        [
            ParaSpec("CHAPTER 4 • CONCLUSION & FUTURE WORK", size_pt=11, color=CYAN, bold=True, space_after_pt=4),
            ParaSpec("BlockCity RTOS: Real-Time Physical-Digital City Twin", size_pt=28, color=WHITE, bold=True, space_after_pt=0),
        ],
        pad_lr_in=0, pad_tb_in=0,
    )
    s12.add_card(
        0.75, 1.95, 5.75, 3.35,
        "Key Achievements",
        [
            "Satisfies all 10 of 10 Real-Time Systems & IoT practicum modules cleanly.",
            "7/7 unit tests pass; 3 PlatformIO targets compile cleanly with NimBLE & PWM LEDs.",
            "FOMO v3 (160x160 int8) reaches Macro F1 = 0.879 & 93.7% recall (0 cross-class errors).",
            "Real DHT11 + MQ-02 readings fuse 50/50 with Virtual building offsets (Sungai/Hutan cool).",
            "Live Three.js 3D Web Twin (/blockcity), Dashboard 2.0 & Supabase PostgreSQL verified.",
        ],
        accent_hex=GREEN, fill_hex=NAVY_LIGHT, border_hex=GREEN, title_pt=14, body_pt=10.5, dark=True,
    )
    s12.add_card(
        6.83, 1.95, 5.75, 3.35,
        "Future Engineering Improvements",
        [
            "Migrate vision node to ESP32-S3 with PIE vector SIMD (<1 s 160x160 inference).",
            "Add 20-25 sparse 1-brick training frames (v4) or hybrid cyan/green blob fallback.",
            "Replace cardboard enclosure & jumper wiring with custom dual-layer PCB & diffused acrylic ring light.",
            "Finalize sparse DHT11 Land A hardware pull-up inspection & multi-city leaderboard.",
        ],
        accent_hex=CYAN, fill_hex=NAVY_LIGHT, border_hex=CYAN, title_pt=14, body_pt=10.5, dark=True,
    )
    s12.add_rect(0.75, 5.62, 11.83, 1.15, fill_hex=BLUE, line_hex=CYAN, line_pt=1.5)
    s12.add_textbox(
        0.95, 5.75, 11.4, 0.90,
        [
            ParaSpec("Thank You — Questions & Live Hardware Demonstration", size_pt=20, color=WHITE, bold=True, align="ctr", space_after_pt=4),
            ParaSpec("Repository: github.com/Jack-of-all-trades-04/IOT9-BlockCity-RTOS  |  Group IOT-9 — Electrical Engineering UI", size_pt=11, color="E0F2FE", align="ctr", space_after_pt=0),
        ],
        pad_lr_in=0, pad_tb_in=0,
    )

    pkg.write(OUTPUT_PPTX)
    print(f"Successfully created {OUTPUT_PPTX} ({OUTPUT_PPTX.stat().st_size:,} bytes, {len(pkg.slides)} slides)")


if __name__ == "__main__":
    build_deck()
