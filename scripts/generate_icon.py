#!/usr/bin/env python3
"""
Generate high-quality multi-resolution icons for NiceTerm.
Outputs:
- resources/niceterm.svg (Vector SVG)
- resources/niceterm-512.png
- resources/niceterm-256.png
- resources/niceterm-128.png
- resources/niceterm-64.png
- resources/niceterm-48.png
- resources/niceterm-32.png
- resources/niceterm-16.png
- resources/niceterm.ico (Windows multi-res ICO)
"""

import os
import math
from PIL import Image, ImageDraw, ImageFilter

def create_svg(output_path):
    svg_content = '''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 512 512" width="512" height="512">
  <defs>
    <!-- Background Gradient -->
    <linearGradient id="bgGrad" x1="0%" y1="0%" x2="100%" y2="100%">
      <stop offset="0%" stop-color="#0f172a" />
      <stop offset="50%" stop-color="#1e1b4b" />
      <stop offset="100%" stop-color="#090d16" />
    </linearGradient>

    <!-- Outer Rim Glow -->
    <linearGradient id="rimGrad" x1="0%" y1="0%" x2="100%" y2="100%">
      <stop offset="0%" stop-color="#38bdf8" stop-opacity="0.8" />
      <stop offset="40%" stop-color="#818cf8" stop-opacity="0.4" />
      <stop offset="100%" stop-color="#06b6d4" stop-opacity="0.1" />
    </linearGradient>

    <!-- Chevron Gradient -->
    <linearGradient id="chevronGrad" x1="0%" y1="0%" x2="100%" y2="100%">
      <stop offset="0%" stop-color="#38bdf8" />
      <stop offset="100%" stop-color="#06b6d4" />
    </linearGradient>

    <!-- Cursor Gradient -->
    <linearGradient id="cursorGrad" x1="0%" y1="0%" x2="100%" y2="100%">
      <stop offset="0%" stop-color="#34d399" />
      <stop offset="100%" stop-color="#10b981" />
    </linearGradient>

    <!-- Drop Shadow Filter -->
    <filter id="shadow" x="-10%" y="-10%" width="130%" height="130%">
      <feDropShadow dx="0" dy="12" stdDeviation="16" flood-color="#000000" flood-opacity="0.6" />
    </filter>

    <!-- Glow Filter -->
    <filter id="neonGlow" x="-20%" y="-20%" width="140%" height="140%">
      <feGaussianBlur stdDeviation="8" result="blur" />
      <feMerge>
        <feMergeNode in="blur" />
        <feMergeNode in="SourceGraphic" />
      </feMerge>
    </filter>
  </defs>

  <!-- Base Squircle with Shadow -->
  <rect x="32" y="32" width="448" height="448" rx="100" ry="100" fill="url(#bgGrad)" filter="url(#shadow)" stroke="url(#rimGrad)" stroke-width="4" />

  <!-- Inner Terminal Header Line -->
  <line x1="64" y1="116" x2="448" y2="116" stroke="#334155" stroke-width="2" stroke-opacity="0.6" />

  <!-- Window Control Dots -->
  <circle cx="84" cy="74" r="9" fill="#f43f5e" />
  <circle cx="114" cy="74" r="9" fill="#fbbf24" />
  <circle cx="144" cy="74" r="9" fill="#10b981" />

  <!-- Stylized Terminal Command Prompt Chevron '>' -->
  <path d="M 120 180 L 230 270 L 120 360" fill="none" stroke="url(#chevronGrad)" stroke-width="36" stroke-linecap="round" stroke-linejoin="round" filter="url(#neonGlow)" />

  <!-- Glowing Blinking Terminal Cursor Block '_' -->
  <rect x="270" y="324" width="110" height="34" rx="8" fill="url(#cursorGrad)" filter="url(#neonGlow)" />

  <!-- Subtle 'N' Accent Line (Connecting nodes) -->
  <path d="M 370 180 L 410 210 L 370 240" fill="none" stroke="#6366f1" stroke-width="6" stroke-linecap="round" stroke-linejoin="round" opacity="0.4" />
</svg>
'''
    with open(output_path, 'w', encoding='utf-8') as f:
        f.write(svg_content.strip())
    print(f"Created SVG: {output_path}")

def render_master_icon(size=1024):
    """Render high-resolution master icon with Pillow at 1024x1024 (supersampled)."""
    img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)

    scale = size / 512.0

    # 1. Outer subtle shadow
    shadow_offset = int(14 * scale)
    shadow_margin = int(32 * scale)
    r = int(100 * scale)
    
    shadow_img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    s_draw = ImageDraw.Draw(shadow_img)
    s_draw.rounded_rectangle(
        [shadow_margin, shadow_margin + shadow_offset, size - shadow_margin, size - shadow_margin + shadow_offset],
        radius=r,
        fill=(0, 0, 0, 140)
    )
    shadow_img = shadow_img.filter(ImageFilter.GaussianBlur(int(20 * scale)))
    img = Image.alpha_composite(shadow_img, img)
    draw = ImageDraw.Draw(img)

    # 2. Main squircle background gradient
    bg_box = [shadow_margin, shadow_margin, size - shadow_margin, size - shadow_margin]
    
    # Render gradient into a mask
    bg_mask = Image.new("L", (size, size), 0)
    bg_mask_draw = ImageDraw.Draw(bg_mask)
    bg_mask_draw.rounded_rectangle(bg_box, radius=r, fill=255)

    grad_layer = Image.new("RGBA", (size, size))
    for y in range(size):
        ratio = y / size
        # #0f172a (15, 23, 42) -> #1e1b4b (30, 27, 75) -> #090d16 (9, 13, 22)
        if ratio < 0.6:
            sub = ratio / 0.6
            red = int(15 + (30 - 15) * sub)
            green = int(23 + (27 - 23) * sub)
            blue = int(42 + (75 - 42) * sub)
        else:
            sub = (ratio - 0.6) / 0.4
            red = int(30 + (9 - 30) * sub)
            green = int(27 + (13 - 27) * sub)
            blue = int(75 + (22 - 75) * sub)
        line_draw = ImageDraw.Draw(grad_layer)
        line_draw.line([(0, y), (size, y)], fill=(red, green, blue, 255))

    img.paste(grad_layer, (0, 0), bg_mask)
    draw = ImageDraw.Draw(img)

    # 3. Outer border rim (Cyan/Indigo highlight)
    draw.rounded_rectangle(bg_box, radius=r, outline=(56, 189, 248, 180), width=int(4 * scale))

    # 4. Terminal Header Line
    header_y = int(116 * scale)
    draw.line(
        [(int(64 * scale), header_y), (int(448 * scale), header_y)],
        fill=(51, 65, 85, 140),
        width=int(2 * scale)
    )

    # 5. Three control dots
    dot_radius = int(9 * scale)
    dot_y = int(74 * scale)
    dots = [
        (int(84 * scale), (244, 63, 94, 255)),   # Red
        (int(114 * scale), (251, 191, 36, 255)), # Yellow
        (int(144 * scale), (16, 185, 129, 255))  # Green
    ]
    for x, color in dots:
        draw.ellipse([x - dot_radius, dot_y - dot_radius, x + dot_radius, dot_y + dot_radius], fill=color)

    # 6. Neon Terminal Chevron '>'
    # Path: (120, 180) -> (230, 270) -> (120, 360)
    chev_w = int(36 * scale)
    pts = [
        (int(120 * scale), int(180 * scale)),
        (int(230 * scale), int(270 * scale)),
        (int(120 * scale), int(360 * scale))
    ]
    
    # Outer glow for chevron
    glow_img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    g_draw = ImageDraw.Draw(glow_img)
    g_draw.line([pts[0], pts[1]], fill=(6, 182, 212, 160), width=chev_w + int(14 * scale), joint="round")
    g_draw.line([pts[1], pts[2]], fill=(6, 182, 212, 160), width=chev_w + int(14 * scale), joint="round")
    glow_img = glow_img.filter(ImageFilter.GaussianBlur(int(10 * scale)))
    img = Image.alpha_composite(img, glow_img)
    draw = ImageDraw.Draw(img)

    # Sharp chevron foreground
    draw.line([pts[0], pts[1]], fill=(56, 189, 248, 255), width=chev_w, joint="round")
    draw.line([pts[1], pts[2]], fill=(6, 182, 212, 255), width=chev_w, joint="round")
    # Cap circles for round ends
    cap_r = chev_w // 2
    for p in pts:
        draw.ellipse([p[0] - cap_r, p[1] - cap_r, p[0] + cap_r, p[1] + cap_r], fill=(56, 189, 248, 255))

    # 7. Neon Terminal Cursor '_'
    cur_x = int(270 * scale)
    cur_y = int(324 * scale)
    cur_w = int(112 * scale)
    cur_h = int(36 * scale)
    cur_r = int(9 * scale)

    # Cursor glow
    cur_glow = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    cg_draw = ImageDraw.Draw(cur_glow)
    cg_draw.rounded_rectangle([cur_x, cur_y, cur_x + cur_w, cur_y + cur_h], radius=cur_r, fill=(52, 211, 153, 180))
    cur_glow = cur_glow.filter(ImageFilter.GaussianBlur(int(8 * scale)))
    img = Image.alpha_composite(img, cur_glow)
    draw = ImageDraw.Draw(img)

    # Cursor block foreground
    draw.rounded_rectangle([cur_x, cur_y, cur_x + cur_w, cur_y + cur_h], radius=cur_r, fill=(52, 211, 153, 255))

    # Subtle prompt accent '>' in top-right area
    acc_pts = [
        (int(360 * scale), int(180 * scale)),
        (int(390 * scale), int(205 * scale)),
        (int(360 * scale), int(230 * scale))
    ]
    draw.line([acc_pts[0], acc_pts[1]], fill=(129, 140, 248, 100), width=int(6 * scale), joint="round")
    draw.line([acc_pts[1], acc_pts[2]], fill=(129, 140, 248, 100), width=int(6 * scale), joint="round")

    return img

def main():
    res_dir = os.path.abspath("resources")
    os.makedirs(res_dir, exist_ok=True)

    # 1. Create Vector SVG
    svg_path = os.path.join(res_dir, "niceterm.svg")
    create_svg(svg_path)

    # 2. Render Master Image
    master = render_master_icon(size=1024)

    # 3. Generate PNGs at multiple resolutions
    sizes = [512, 256, 128, 64, 48, 32, 16]
    png_images = {}
    for s in sizes:
        resized = master.resize((s, s), Image.Resampling.LANCZOS)
        out_png = os.path.join(res_dir, f"niceterm-{s}.png" if s != 512 else "niceterm.png")
        resized.save(out_png, "PNG")
        png_images[s] = resized
        print(f"Generated PNG: {out_png}")

    # Also save standard niceterm-512.png
    png_512 = os.path.join(res_dir, "niceterm-512.png")
    png_images[512].save(png_512, "PNG")

    # 4. Generate Windows Multi-Resolution .ico file
    ico_path = os.path.join(res_dir, "niceterm.ico")
    ico_sizes = [(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)]
    
    # Generate list of images for ICO
    ico_imgs = []
    for s, _ in ico_sizes:
        ico_imgs.append(master.resize((s, s), Image.Resampling.LANCZOS))

    # Save multi-res ICO
    master.save(ico_path, format="ICO", sizes=ico_sizes)
    print(f"Generated multi-resolution ICO: {ico_path}")

if __name__ == "__main__":
    main()

