"""Generate Page_Gate_BG.png: hand-drawn black ink fortress gate & desk on ruled notebook paper."""

import math
import os
import random
from pathlib import Path
from PIL import Image, ImageDraw, ImageFilter


WIDTH = 1920
HEIGHT = 1080
SCALE = 2  # 2x supersampling for crisp, anti-aliased organic ink strokes
BG_COLOR = (229, 229, 224)  # #E5E5E0 off-white notebook paper
RULED_LINE_COLOR = (188, 190, 186)
RULED_SPACING = 52
INK_COLOR = (22, 22, 24, 248)
INK_SOFT = (28, 28, 30, 175)
INK_WASH = (35, 35, 38, 55)


def S(val):
    """Scale coordinate/dimension by supersampling factor."""
    return val * SCALE


def SP(pt):
    """Scale a (x, y) point."""
    return (pt[0] * SCALE, pt[1] * SCALE)


def lerp(a, b, t):
    return a + (b - a) * t


def create_paper_background(width: int, height: int, seed: int = 42) -> Image.Image:
    """Create #E5E5E0 off-white paper with subtle grain and horizontal ruled lines every 52px."""
    rng = random.Random(seed)
    base = Image.new("RGB", (width, height), BG_COLOR)

    # Subtle paper grain at 1/2 resolution and upscaled softly for realistic paper fiber feel
    grain_w, grain_h = width // 2, height // 2
    grain_img = Image.new("RGB", (grain_w, grain_h))
    px = grain_img.load()
    br, bg_g, bb = BG_COLOR
    for y in range(grain_h):
        for x in range(grain_w):
            # Subtle warm/cool paper variation +/- 4
            delta = rng.randint(-4, 4)
            # Tiny bit of extra warm speckle
            speck = -3 if rng.random() < 0.015 else 0
            r = max(0, min(255, br + delta + speck))
            g = max(0, min(255, bg_g + delta + speck))
            b = max(0, min(255, bb + delta + speck - (1 if delta > 0 else 0)))
            px[x, y] = (r, g, b)

    grain_up = grain_img.resize((width, height), Image.Resampling.BILINEAR)
    base = Image.blend(base, grain_up, 0.65)

    # Very faint larger soft paper tone variation
    blotch = Image.new("RGB", (width // 8, height // 8), BG_COLOR)
    bpx = blotch.load()
    for y in range(blotch.height):
        for x in range(blotch.width):
            d = rng.randint(-3, 3)
            bpx[x, y] = (br + d, bg_g + d, bb + d)
    blotch_up = blotch.resize((width, height), Image.Resampling.BICUBIC)
    base = Image.blend(base, blotch_up, 0.35)

    # Clean horizontal grey ruled lines spaced every 52 pixels
    draw = ImageDraw.Draw(base)
    for y in range(RULED_SPACING, height, RULED_SPACING):
        # 2px clean anti-aliased feel: 1px core + 1px soft edge
        draw.line([(0, y), (width - 1, y)], fill=RULED_LINE_COLOR, width=2)

    return base.convert("RGBA")


def organic_points(p0, p1, step=14.0, wobble=1.5, seed=0, taper_ends=True):
    """Subdivide a segment into smoothly wobbling hand-drawn points (1x coordinates)."""
    x0, y0 = p0
    x1, y1 = p1
    dx = x1 - x0
    dy = y1 - y0
    dist = math.hypot(dx, dy)
    if dist < 1e-3:
        return [p0, p1]

    nx = -dy / dist
    ny = dx / dist
    n_steps = max(2, int(math.ceil(dist / step)))

    rng = random.Random(seed)
    phase1 = rng.uniform(0, math.tau)
    phase2 = rng.uniform(0, math.tau)
    freq1 = rng.uniform(1.2, 2.5)
    freq2 = rng.uniform(3.0, 5.5)
    bow = rng.uniform(-0.6, 0.6) * wobble

    pts = []
    for i in range(n_steps + 1):
        t = i / n_steps
        env = math.sin(math.pi * t) if taper_ends else 1.0
        wave = (
            math.sin(t * freq1 * math.pi + phase1) * 0.55
            + math.sin(t * freq2 * math.pi + phase2) * 0.25
        ) * wobble
        jitter = rng.uniform(-0.32, 0.32) * wobble
        offset = (bow * math.sin(math.pi * t) + wave + jitter) * (0.25 + 0.75 * env)
        if i == 0 or i == n_steps:
            offset *= 0.25
        pts.append((x0 + dx * t + nx * offset, y0 + dy * t + ny * offset))
    return pts


def draw_ink_polyline(draw, points, width=5.0, color=INK_COLOR, round_joints=True):
    """Draw a smooth ink polyline on the 2x supersampled canvas."""
    if len(points) < 2:
        return
    spts = [SP(p) for p in points]
    sw = max(1, int(round(S(width))))
    draw.line(spts, fill=color, width=sw, joint="curve")
    if round_joints and sw >= 3:
        r = sw * 0.45
        for x, y in spts:
            draw.ellipse([x - r, y - r, x + r, y + r], fill=color)


def ink_line(
    draw,
    p0,
    p1,
    width=5.0,
    wobble=1.4,
    seed=0,
    color=INK_COLOR,
    overshoot=0.0,
    double_pass=True,
):
    """Draw a single hand-sketched ink line with optional architectural corner overshoot."""
    x0, y0 = p0
    x1, y1 = p1
    dx, dy = x1 - x0, y1 - y0
    dist = math.hypot(dx, dy)
    if dist < 0.5:
        return

    if overshoot > 0:
        ux, uy = dx / dist, dy / dist
        p0_ext = (x0 - ux * overshoot, y0 - uy * overshoot)
        p1_ext = (x1 + ux * overshoot, y1 + uy * overshoot)
    else:
        p0_ext, p1_ext = p0, p1

    pts = organic_points(p0_ext, p1_ext, step=12.0, wobble=wobble, seed=seed)
    draw_ink_polyline(draw, pts, width=width, color=color, round_joints=True)

    # Subtle second pen pass for hand-drawn ink texture
    if double_pass and dist > 20 and width >= 3.0:
        pts2 = organic_points(p0, p1, step=16.0, wobble=wobble * 1.15, seed=seed + 991)
        draw_ink_polyline(
            draw,
            pts2,
            width=max(1.5, width * 0.45),
            color=(color[0], color[1], color[2], int(color[3] * 0.55)),
            round_joints=False,
        )


def ink_polygon(
    draw,
    vertices,
    width=5.0,
    wobble=1.3,
    seed=100,
    color=INK_COLOR,
    overshoot=2.0,
    closed=True,
    double_pass=True,
):
    """Draw a hand-sketched polygon edge by edge."""
    n = len(vertices)
    count = n if closed else n - 1
    for i in range(count):
        p0 = vertices[i]
        p1 = vertices[(i + 1) % n]
        ink_line(
            draw,
            p0,
            p1,
            width=width,
            wobble=wobble,
            seed=seed + i * 37,
            color=color,
            overshoot=overshoot,
            double_pass=double_pass,
        )


def ink_rect(draw, x0, y0, x1, y1, width=5.0, wobble=1.2, seed=200, color=INK_COLOR, overshoot=2.0):
    ink_polygon(
        draw,
        [(x0, y0), (x1, y0), (x1, y1), (x0, y1)],
        width=width,
        wobble=wobble,
        seed=seed,
        color=color,
        overshoot=overshoot,
        closed=True,
    )


def ink_arc_points(cx, cy, rx, ry, start_deg, end_deg, steps=28, wobble=1.2, seed=0):
    """Generate organic arc points."""
    rng = random.Random(seed)
    phase = rng.uniform(0, math.tau)
    pts = []
    for i in range(steps + 1):
        t = i / steps
        ang = math.radians(lerp(start_deg, end_deg, t))
        env = math.sin(math.pi * t)
        rad_jit = (math.sin(t * 3.5 * math.pi + phase) * 0.65 + rng.uniform(-0.35, 0.35)) * wobble * env
        px = cx + (rx + rad_jit) * math.cos(ang)
        py = cy + (ry + rad_jit) * math.sin(ang)
        pts.append((px, py))
    return pts


def ink_arc(draw, cx, cy, rx, ry, start_deg, end_deg, width=5.0, wobble=1.1, seed=0, color=INK_COLOR):
    pts = ink_arc_points(cx, cy, rx, ry, start_deg, end_deg, steps=32, wobble=wobble, seed=seed)
    draw_ink_polyline(draw, pts, width=width, color=color, round_joints=True)
    if width >= 3.5:
        pts2 = ink_arc_points(cx, cy, rx, ry, start_deg, end_deg, steps=24, wobble=wobble * 1.2, seed=seed + 511)
        draw_ink_polyline(
            draw,
            pts2,
            width=width * 0.42,
            color=(color[0], color[1], color[2], int(color[3] * 0.5)),
            round_joints=False,
        )


def ink_circle(draw, cx, cy, r, width=4.0, wobble=0.8, seed=0, color=INK_COLOR):
    ink_arc(draw, cx, cy, r, r, 0, 360, width=width, wobble=wobble, seed=seed, color=color)


def hatch_rect(draw, x0, y0, x1, y1, spacing=8.5, angle_deg=45, width=1.8, seed=0, color=INK_SOFT):
    """Draw diagonal hand-sketched ink hatching inside an axis-aligned rectangle."""
    rng = random.Random(seed)
    rad = math.radians(angle_deg)
    dx = math.cos(rad)
    dy = math.sin(rad)
    # Project corners onto normal (-dy, dx)
    nx, ny = -dy, dx
    corners = [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
    projs = [cx * nx + cy * ny for cx, cy in corners]
    p_min, p_max = min(projs), max(projs)

    # Clip line t*d + p*n against [x0, x1] x [y0, y1]
    p = p_min + spacing * 0.5
    idx = 0
    while p < p_max:
        # Intersect with box edges
        ts = []
        if abs(dx) > 1e-6:
            for xb in (x0, x1):
                t = (xb - p * nx) / dx
                yb = p * ny + t * dy
                if y0 - 0.5 <= yb <= y1 + 0.5:
                    ts.append(t)
        if abs(dy) > 1e-6:
            for yb in (y0, y1):
                t = (yb - p * ny) / dy
                xb = p * nx + t * dx
                if x0 - 0.5 <= xb <= x1 + 0.5:
                    ts.append(t)
        if len(ts) >= 2:
            t_min, t_max = min(ts), max(ts)
            if t_max - t_min > 3.0:
                p_start = (p * nx + t_min * dx, p * ny + t_min * dy)
                p_end = (p * nx + t_max * dx, p * ny + t_max * dy)
                ink_line(
                    draw,
                    p_start,
                    p_end,
                    width=width,
                    wobble=0.65,
                    seed=seed + idx * 17,
                    color=color,
                    double_pass=False,
                )
        p += spacing + rng.uniform(-1.0, 1.0)
        idx += 1


def hatch_polygon(draw, poly, spacing=9.0, angle_deg=45, width=1.8, seed=0, color=INK_SOFT):
    """Hatch clipped to a convex or simple polygon using scan-line intersections."""
    rng = random.Random(seed)
    rad = math.radians(angle_deg)
    dx, dy = math.cos(rad), math.sin(rad)
    nx, ny = -dy, dx
    projs = [px * nx + py * ny for px, py in poly]
    p_min, p_max = min(projs), max(projs)

    p = p_min + spacing * 0.5
    idx = 0
    n = len(poly)
    while p < p_max:
        ts = []
        for i in range(n):
            ax, ay = poly[i]
            bx, by = poly[(i + 1) % n]
            pa = ax * nx + ay * ny
            pb = bx * nx + by * ny
            if (pa <= p < pb) or (pb <= p < pa):
                u = (p - pa) / (pb - pa)
                ix = lerp(ax, bx, u)
                iy = lerp(ay, by, u)
                t = ix * dx + iy * dy
                ts.append(t)
        ts.sort()
        for k in range(0, len(ts) - 1, 2):
            if ts[k + 1] - ts[k] > 3.0:
                p_start = (p * nx + ts[k] * dx, p * ny + ts[k] * dy)
                p_end = (p * nx + ts[k + 1] * dx, p * ny + ts[k + 1] * dy)
                ink_line(
                    draw,
                    p_start,
                    p_end,
                    width=width,
                    wobble=0.6,
                    seed=seed + idx * 19 + k,
                    color=color,
                    double_pass=False,
                )
        p += spacing + rng.uniform(-1.0, 1.0)
        idx += 1


def draw_stone_bricks_wall(
    draw,
    x_start,
    x_end,
    y_top,
    y_bottom,
    row_height=42,
    brick_w=92,
    seed_base=1000,
    exclusions=None,
    exclude_ellipse=None,
):
    """Draw coursed stone bricks with organic mortar lines, cracks, and subtle stone shading."""
    exclusions = exclusions or []
    rng = random.Random(seed_base)

    def is_blocked_pt(px, py):
        for ex0, ey0, ex1, ey1 in exclusions:
            if ex0 <= px <= ex1 and ey0 <= py <= ey1:
                return True
        if exclude_ellipse is not None:
            ecx, ecy, erx, ery = exclude_ellipse
            if py >= ecy - ery - 2 and py <= ecy + 4:
                if ((px - ecx) / erx) ** 2 + ((py - ecy) / ery) ** 2 <= 1.02:
                    return True
        return False

    def inside_exclusion(x0, y0, x1, y1):
        cx, cy = (x0 + x1) * 0.5, (y0 + y1) * 0.5
        return is_blocked_pt(cx, cy) or is_blocked_pt(x0, y0) or is_blocked_pt(x1, y1)

    # Draw horizontal mortar courses
    y = y_top
    row_ys = [y_top]
    while y + row_height < y_bottom - 14:
        y += row_height + rng.randint(-4, 4)
        row_ys.append(y)
    row_ys.append(y_bottom)

    for r in range(len(row_ys) - 1):
        ry0 = row_ys[r]
        ry1 = row_ys[r + 1]
        offset = (brick_w * 0.5) if (r % 2 == 1) else 0
        x = x_start - offset

        # Horizontal course line (broken cleanly around exclusions)
        if r > 0:
            step_x = 6
            drawing = False
            cur_start = x_start
            for sx in range(int(x_start), int(x_end) + 1, step_x):
                blocked = is_blocked_pt(sx, ry0)
                if not blocked and not drawing:
                    cur_start = sx
                    drawing = True
                elif blocked and drawing:
                    if sx - cur_start > 10:
                        ink_line(
                            draw,
                            (cur_start, ry0),
                            (sx - step_x, ry0),
                            width=3.8,
                            wobble=1.3,
                            seed=seed_base + r * 101 + cur_start,
                            color=INK_COLOR,
                        )
                    drawing = False
            if drawing and x_end - cur_start > 10:
                ink_line(
                    draw,
                    (cur_start, ry0),
                    (x_end, ry0),
                    width=3.8,
                    wobble=1.3,
                    seed=seed_base + r * 101 + cur_start,
                    color=INK_COLOR,
                )

        # Vertical brick joints
        col = 0
        while x < x_end:
            bw = brick_w + rng.randint(-16, 18)
            jx = x + bw
            if x_start + 12 < jx < x_end - 12:
                if not inside_exclusion(jx - 2, ry0 + 2, jx + 2, ry1 - 2):
                    ink_line(
                        draw,
                        (jx, ry0),
                        (jx, ry1),
                        width=3.6,
                        wobble=1.1,
                        seed=seed_base + r * 503 + col * 29,
                        color=INK_COLOR,
                        overshoot=1.0,
                    )
                    # Occasional tiny stone corner crack
                    if rng.random() < 0.25:
                        cx = jx + rng.choice([-1, 1]) * rng.uniform(8, 22)
                        cy = ry0 + rng.uniform(6, (ry1 - ry0) * 0.5)
                        if not is_blocked_pt(cx, cy):
                            ink_line(
                                draw,
                                (jx, cy),
                                (cx, cy + rng.uniform(-5, 8)),
                                width=1.8,
                                wobble=0.8,
                                seed=seed_base + r * 709 + col,
                                color=INK_SOFT,
                                double_pass=False,
                            )
                    # Occasional light corner hatch on some stones for hand-drawn texture
                    if rng.random() < 0.16 and not inside_exclusion(jx - 32, ry0 + 2, jx - 2, ry0 + 20):
                        hatch_rect(
                            draw,
                            max(x_start + 4, jx - 28),
                            ry0 + 4,
                            jx - 4,
                            ry0 + 18,
                            spacing=6.5,
                            angle_deg=42,
                            width=1.5,
                            seed=seed_base + r * 313 + col,
                            color=(30, 30, 34, 110),
                        )
            x = jx
            col += 1


def draw_fortress_top(draw):
    """Draw the top-left & top-center fortress gate, left arched barred window, and top-right stone brick wall."""
    # Geometry layout (leaving center/right ruled paper open below y=300)
    # Left wall: x = 0..432, y = 0..232
    # Gatehouse: x = 432..908, y = 0..280 (pilasters + grand arched double wooden doors)
    # Right wall: x = 908..1920, y = 0..222

    wall_left_y = 232
    wall_right_y = 222
    gate_x0, gate_x1 = 432, 908
    gate_cx = (gate_x0 + gate_x1) * 0.5  # 670
    gate_base_y = 280

    # Window on the left wall: centered at x = 215
    win_cx = 215
    win_w = 104
    win_x0 = win_cx - win_w * 0.5  # 163
    win_x1 = win_cx + win_w * 0.5  # 267
    win_arch_y = 92
    win_sill_y = 192
    win_rx = win_w * 0.5
    win_ry = 46

    # Gate door opening (positioned cleanly below cornice at y=36)
    door_w = 276
    door_x0 = gate_cx - door_w * 0.5  # 532
    door_x1 = gate_cx + door_w * 0.5  # 808
    door_arch_y = 144
    door_rx = door_w * 0.5  # 138
    door_ry = 64

    # Exclusions so regular stone bricks don't cut into the window arch/frame
    left_exclusions = [
        (win_x0 - 22, win_arch_y, win_x1 + 22, win_sill_y + 20),
    ]
    win_exclude_ellipse = (win_cx, win_arch_y, win_rx + 22, win_ry + 20)

    # 1. Left stone brick wall (x=0..432, y=0..232)
    draw_stone_bricks_wall(
        draw,
        x_start=0,
        x_end=gate_x0,
        y_top=0,
        y_bottom=wall_left_y - 14,
        row_height=43,
        brick_w=96,
        seed_base=1100,
        exclusions=left_exclusions,
        exclude_ellipse=win_exclude_ellipse,
    )

    # Bottom heavy stone plinth / molding on left wall
    ink_line(draw, (0, wall_left_y - 14), (gate_x0, wall_left_y - 14), width=4.5, wobble=1.1, seed=1201)
    ink_line(draw, (0, wall_left_y), (gate_x0, wall_left_y), width=5.6, wobble=1.2, seed=1202)
    # Subtle floor contact shadow hatching under left wall
    hatch_rect(draw, 6, wall_left_y + 2, gate_x0 - 6, wall_left_y + 15, spacing=8, angle_deg=-52, width=1.6, seed=1205, color=(28, 28, 32, 115))

    # 2. Arched Barred Window (left wall)
    win_poly = ink_arc_points(win_cx, win_arch_y, win_rx, win_ry, 180, 360, steps=22, wobble=0.4, seed=1301)
    win_poly += [(win_x1, win_sill_y), (win_x0, win_sill_y)]
    draw.polygon([SP(p) for p in win_poly], fill=(35, 35, 38, 38))
    hatch_polygon(draw, win_poly, spacing=7.5, angle_deg=45, width=1.6, seed=1302, color=(24, 24, 26, 125))
    hatch_polygon(draw, win_poly, spacing=10.5, angle_deg=-45, width=1.3, seed=1303, color=(24, 24, 26, 80))

    # Window stone arch voussoirs (outer arch + radial stones)
    outer_rx = win_rx + 20
    outer_ry = win_ry + 18
    ink_arc(draw, win_cx, win_arch_y, outer_rx, outer_ry, 180, 360, width=4.6, wobble=1.1, seed=1310)
    ink_arc(draw, win_cx, win_arch_y, win_rx, win_ry, 180, 360, width=5.4, wobble=0.9, seed=1311)

    num_win_voussoirs = 7
    for i in range(num_win_voussoirs + 1):
        ang = math.radians(lerp(180, 360, i / num_win_voussoirs))
        p_in = (win_cx + win_rx * math.cos(ang), win_arch_y + win_ry * math.sin(ang))
        p_out = (win_cx + outer_rx * math.cos(ang), win_arch_y + outer_ry * math.sin(ang))
        ink_line(draw, p_in, p_out, width=3.2, wobble=0.7, seed=1320 + i * 13)

    # Window jamb sides & stone sill
    ink_line(draw, (win_x0, win_arch_y), (win_x0, win_sill_y), width=5.2, wobble=0.9, seed=1330)
    ink_line(draw, (win_x1, win_arch_y), (win_x1, win_sill_y), width=5.2, wobble=0.9, seed=1331)
    for side_x, s_seed in ((win_x0, 1340), (win_x1, 1350)):
        out_x = side_x - 20 if side_x == win_x0 else side_x + 20
        ink_line(draw, (out_x, win_arch_y), (out_x, win_sill_y), width=3.8, wobble=1.0, seed=s_seed)
        for jy in (win_arch_y + 34, win_arch_y + 68):
            ink_line(draw, (side_x, jy), (out_x, jy), width=3.2, wobble=0.7, seed=s_seed + jy)

    # Heavy protruding stone sill
    ink_rect(draw, win_x0 - 24, win_sill_y, win_x1 + 24, win_sill_y + 16, width=4.8, wobble=1.0, seed=1360)
    hatch_rect(draw, win_x0 - 20, win_sill_y + 17, win_x1 + 20, win_sill_y + 24, spacing=7, angle_deg=-50, width=1.4, seed=1361, color=(25, 25, 28, 120))

    # Iron bars inside window (3 vertical + 2 horizontal)
    for idx, frac in enumerate((0.25, 0.50, 0.75)):
        bx = lerp(win_x0, win_x1, frac)
        dx = bx - win_cx
        top_y = win_arch_y - win_ry * math.sqrt(max(0.0, 1.0 - (dx / win_rx) ** 2))
        ink_line(draw, (bx, top_y + 2), (bx, win_sill_y - 1), width=4.4, wobble=0.7, seed=1370 + idx * 11)

    for idx, hy in enumerate((win_arch_y + 22, win_arch_y + 62)):
        ink_line(draw, (win_x0 + 2, hy), (win_x1 - 2, hy), width=3.8, wobble=0.7, seed=1380 + idx * 17)
        for frac in (0.25, 0.50, 0.75):
            bx = lerp(win_x0, win_x1, frac)
            ink_circle(draw, bx, hy, 3.2, width=2.2, wobble=0.3, seed=1390 + int(bx) + idx)

    # 3. Right stone brick wall extending to the top-right (x=908..1920, y=0..222)
    draw_stone_bricks_wall(
        draw,
        x_start=gate_x1,
        x_end=WIDTH,
        y_top=0,
        y_bottom=wall_right_y - 14,
        row_height=42,
        brick_w=104,
        seed_base=2100,
    )
    ink_line(draw, (gate_x1, wall_right_y - 14), (WIDTH, wall_right_y - 14), width=4.4, wobble=1.2, seed=2201)
    ink_line(draw, (gate_x1, wall_right_y), (WIDTH, wall_right_y), width=5.6, wobble=1.2, seed=2202)
    hatch_rect(draw, gate_x1 + 6, wall_right_y + 2, WIDTH - 6, wall_right_y + 14, spacing=8.5, angle_deg=-52, width=1.5, seed=2205, color=(28, 28, 32, 110))

    # 4. Fortress Gatehouse Structure (top-center, x=432..908)
    pil_w = 70
    pil_l_x0, pil_l_x1 = gate_x0, gate_x0 + pil_w  # 432..502
    pil_r_x0, pil_r_x1 = gate_x1 - pil_w, gate_x1  # 838..908

    # Top parapet / cornice across gatehouse (cleanly above arch keystone)
    ink_line(draw, (gate_x0 - 8, 24), (gate_x1 + 8, 24), width=5.4, wobble=1.2, seed=3001)
    ink_line(draw, (gate_x0 - 8, 37), (gate_x1 + 8, 37), width=4.4, wobble=1.1, seed=3002)
    for bx in range(gate_x0 + 42, gate_x1 - 20, 68):
        ink_line(draw, (bx, 0), (bx, 24), width=3.8, wobble=0.9, seed=3010 + bx)
        ink_line(draw, (bx + 24, 24), (bx + 24, 37), width=3.2, wobble=0.7, seed=3020 + bx)

    # Left & Right Stone Buttresses (Quoin stones)
    for bx0, bx1, b_seed in ((pil_l_x0, pil_l_x1, 3100), (pil_r_x0, pil_r_x1, 3200)):
        ink_rect(draw, bx0, 37, bx1, gate_base_y, width=5.4, wobble=1.2, seed=b_seed)
        ink_rect(draw, bx0 - 6, gate_base_y - 22, bx1 + 6, gate_base_y + 4, width=5.0, wobble=1.0, seed=b_seed + 5)
        hatch_rect(draw, bx0 - 4, gate_base_y + 5, bx1 + 4, gate_base_y + 18, spacing=7.5, angle_deg=-52, width=1.6, seed=b_seed + 9, color=(26, 26, 30, 125))

        cy = 78
        idx = 0
        while cy < gate_base_y - 28:
            ink_line(draw, (bx0, cy), (bx1, cy), width=3.6, wobble=0.9, seed=b_seed + 20 + idx)
            jx = lerp(bx0, bx1, 0.36 if idx % 2 == 0 else 0.64)
            ink_line(draw, (jx, cy - 39), (jx, cy), width=3.0, wobble=0.8, seed=b_seed + 40 + idx)
            if idx % 2 == 0:
                hatch_rect(draw, bx0 + 4, cy - 18, bx0 + 24, cy - 3, spacing=6.5, angle_deg=45, width=1.4, seed=b_seed + 60 + idx, color=(30, 30, 34, 95))
            cy += 41
            idx += 1

    # Grand Gate Archway Voussoirs
    gate_outer_rx = door_rx + 28
    gate_outer_ry = door_ry + 24

    # Spandrel masonry between buttresses and arch (clipped cleanly around outer arch ellipse)
    draw_stone_bricks_wall(
        draw,
        x_start=pil_l_x1,
        x_end=pil_r_x0,
        y_top=37,
        y_bottom=door_arch_y,
        row_height=34,
        brick_w=78,
        seed_base=3300,
        exclusions=[(door_x0, door_arch_y, door_x1, door_arch_y + 12)],
        exclude_ellipse=(gate_cx, door_arch_y, gate_outer_rx + 2, gate_outer_ry + 2),
    )

    ink_arc(draw, gate_cx, door_arch_y, gate_outer_rx, gate_outer_ry, 180, 360, width=5.2, wobble=1.2, seed=3401)
    ink_arc(draw, gate_cx, door_arch_y, door_rx, door_ry, 180, 360, width=5.8, wobble=1.0, seed=3402)

    num_gate_voussoirs = 11
    for i in range(num_gate_voussoirs + 1):
        ang = math.radians(lerp(180, 360, i / num_gate_voussoirs))
        p_in = (gate_cx + door_rx * math.cos(ang), door_arch_y + door_ry * math.sin(ang))
        p_out = (gate_cx + gate_outer_rx * math.cos(ang), door_arch_y + gate_outer_ry * math.sin(ang))
        ink_line(draw, p_in, p_out, width=3.8, wobble=0.9, seed=3410 + i * 17)

    # Keystone emphasis at top center of arch
    ang_k1 = math.radians(257)
    ang_k2 = math.radians(283)
    k_pts = [
        (gate_cx + door_rx * math.cos(ang_k1), door_arch_y + door_ry * math.sin(ang_k1)),
        (gate_cx + (gate_outer_rx + 5) * math.cos(ang_k1), door_arch_y + (gate_outer_ry + 5) * math.sin(ang_k1)),
        (gate_cx + (gate_outer_rx + 5) * math.cos(ang_k2), door_arch_y + (gate_outer_ry + 5) * math.sin(ang_k2)),
        (gate_cx + door_rx * math.cos(ang_k2), door_arch_y + door_ry * math.sin(ang_k2)),
    ]
    ink_polygon(draw, k_pts, width=4.2, wobble=0.8, seed=3499, overshoot=1.0)

    # Gate jamb pillars inside buttresses
    for jx, j_outer, j_seed in ((door_x0, pil_l_x1, 3500), (door_x1, pil_r_x0, 3510)):
        ink_line(draw, (jx, door_arch_y), (jx, gate_base_y), width=5.6, wobble=0.9, seed=j_seed)
        ink_line(draw, (j_outer, door_arch_y), (j_outer, gate_base_y), width=4.2, wobble=0.9, seed=j_seed + 1)
        for sy in (door_arch_y + 34, door_arch_y + 68, door_arch_y + 102):
            ink_line(draw, (jx, sy), (j_outer, sy), width=3.2, wobble=0.7, seed=j_seed + sy)

    # 5. Double Paneled Wooden Doors (x=532..808, y=arch..274)
    door_bottom_y = gate_base_y - 6  # 274
    ink_line(draw, (gate_cx - 2, door_arch_y - door_ry + 2), (gate_cx - 2, door_bottom_y), width=4.6, wobble=0.7, seed=3601)
    ink_line(draw, (gate_cx + 2, door_arch_y - door_ry + 2), (gate_cx + 2, door_bottom_y), width=3.8, wobble=0.7, seed=3602)

    # Horizontal wooden crossbeam / transom rail across the doors
    transom_y = door_arch_y + 2
    ink_line(draw, (door_x0 + 3, transom_y), (door_x1 - 3, transom_y), width=4.4, wobble=0.8, seed=3605)

    for is_right, (lx0, lx1, l_seed) in enumerate([(door_x0 + 4, gate_cx - 4, 3700), (gate_cx + 4, door_x1 - 4, 3800)]):
        leaf_w = lx1 - lx0
        pad_x = 18
        px0, px1 = lx0 + pad_x, lx1 - pad_x
        p_bot_upper = transom_y + 34

        arch_pts = []
        for i in range(15):
            px = lerp(px0, px1, i / 14)
            dx = px - gate_cx
            py = door_arch_y - door_ry * math.sqrt(max(0.0, 1.0 - (dx / door_rx) ** 2)) + 16
            arch_pts.append((px, py))
        upper_panel_pts = arch_pts + [(px1, p_bot_upper), (px0, p_bot_upper)]
        ink_polygon(draw, upper_panel_pts, width=3.8, wobble=0.8, seed=l_seed + 10, overshoot=1.0)

        inset = 7
        arch_pts_in = []
        for i in range(13):
            px = lerp(px0 + inset, px1 - inset, i / 12)
            dx = px - gate_cx
            py = door_arch_y - door_ry * math.sqrt(max(0.0, 1.0 - (dx / door_rx) ** 2)) + 23
            arch_pts_in.append((px, py))
        ink_polygon(draw, arch_pts_in + [(px1 - inset, p_bot_upper - inset), (px0 + inset, p_bot_upper - inset)], width=2.2, wobble=0.6, seed=l_seed + 15, overshoot=0.5, double_pass=False)

        lp_y0 = p_bot_upper + 14
        lp_y1 = door_bottom_y - 16
        ink_rect(draw, px0, lp_y0, px1, lp_y1, width=3.8, wobble=0.8, seed=l_seed + 20, overshoot=1.2)
        ink_rect(draw, px0 + 7, lp_y0 + 7, px1 - 7, lp_y1 - 7, width=2.2, wobble=0.6, seed=l_seed + 25, overshoot=0.5)

        for plank_i, frac in enumerate((0.33, 0.67)):
            vx = lerp(px0 + 8, px1 - 8, frac)
            ink_line(draw, (vx, lp_y0 + 8), (vx, lp_y1 - 8), width=2.0, wobble=0.7, seed=l_seed + 30 + plank_i, color=INK_SOFT, double_pass=False)
            dx = vx - gate_cx
            top_v = door_arch_y - door_ry * math.sqrt(max(0.0, 1.0 - (dx / door_rx) ** 2)) + 24
            ink_line(draw, (vx, top_v), (vx, p_bot_upper - 8), width=2.0, wobble=0.7, seed=l_seed + 40 + plank_i, color=INK_SOFT, double_pass=False)

        hatch_rect(draw, px0 + 8, lp_y0 + 8, px0 + 26, lp_y0 + 26, spacing=5.5, angle_deg=45, width=1.4, seed=l_seed + 50, color=(28, 28, 32, 110))

        hinge_outer_x = lx1 if is_right else lx0
        hinge_dir = -1 if is_right else 1
        for h_idx, hy in enumerate((door_arch_y + 18, door_bottom_y - 42)):
            hx_end = hinge_outer_x + hinge_dir * (leaf_w * 0.44)
            h_pts = [
                (hinge_outer_x, hy - 7),
                (hx_end - hinge_dir * 10, hy - 6),
                (hx_end, hy),
                (hx_end - hinge_dir * 10, hy + 6),
                (hinge_outer_x, hy + 7),
            ]
            draw.polygon([SP(p) for p in h_pts], fill=(28, 28, 30, 48))
            ink_polygon(draw, h_pts, width=3.0, wobble=0.5, seed=l_seed + 60 + h_idx, overshoot=0.5, double_pass=False)
            for r_frac in (0.25, 0.55, 0.80):
                rx = lerp(hinge_outer_x, hx_end, r_frac)
                ink_circle(draw, rx, hy, 2.5, width=2.0, wobble=0.2, seed=l_seed + 70 + h_idx + int(rx))

        handle_x = (lx0 + 14) if is_right else (lx1 - 14)
        handle_y = lp_y0 - 8
        ink_rect(draw, handle_x - 6, handle_y - 12, handle_x + 6, handle_y + 12, width=2.8, wobble=0.4, seed=l_seed + 80, overshoot=0.5)
        ink_circle(draw, handle_x, handle_y + 5, 8.5, width=3.2, wobble=0.4, seed=l_seed + 85)

    # 6. Stone Gate Threshold Steps at bottom of doorway
    ink_rect(draw, door_x0 - 8, door_bottom_y, door_x1 + 8, door_bottom_y + 15, width=4.8, wobble=1.0, seed=3901)
    ink_rect(draw, door_x0 - 18, door_bottom_y + 15, door_x1 + 18, door_bottom_y + 28, width=4.6, wobble=1.1, seed=3902)
    for sx in (door_x0 + 75, gate_cx, door_x1 - 75):
        ink_line(draw, (sx, door_bottom_y), (sx, door_bottom_y + 15), width=3.0, wobble=0.6, seed=3910 + int(sx))
    for sx in (door_x0 + 40, door_x0 + 120, door_x1 - 120, door_x1 - 40):
        ink_line(draw, (sx, door_bottom_y + 15), (sx, door_bottom_y + 28), width=3.0, wobble=0.6, seed=3920 + int(sx))
    hatch_rect(draw, door_x0 - 16, door_bottom_y + 29, door_x1 + 16, door_bottom_y + 41, spacing=8.0, angle_deg=-52, width=1.6, seed=3930, color=(25, 25, 28, 125))


def rot_pt(x, y, cx, cy, angle_deg):
    rad = math.radians(angle_deg)
    ca, sa = math.cos(rad), math.sin(rad)
    dx, dy = x - cx, y - cy
    return (cx + dx * ca - dy * sa, cy + dx * sa + dy * ca)


def draw_wooden_desk_bottom_left(draw):
    """Draw a hand-drawn black ink rectangular wooden desk/table tilted slightly in 2D top-down perspective."""
    # Placed cleanly in bottom-left corner: x ~ 85..425, y ~ 745..980
    cx, cy = 258, 868
    w, h = 304, 150
    angle = -10.0  # Slight organic tilt

    hw, hh = w * 0.5, h * 0.5
    tl = rot_pt(cx - hw, cy - hh, cx, cy, angle)
    tr = rot_pt(cx + hw, cy - hh, cx, cy, angle)
    br = rot_pt(cx + hw, cy + hh, cx, cy, angle)
    bl = rot_pt(cx - hw, cy + hh, cx, cy, angle)

    # Clean 2D top-down front elevation thickness (straight down)
    thick_dy = 17.0
    bl_bot = (bl[0], bl[1] + thick_dy)
    br_bot = (br[0], br[1] + thick_dy)

    # Soft ground cast shadow hatching below front edge & slight right edge
    shadow_poly = [
        (bl_bot[0] + 6, bl_bot[1]),
        (br_bot[0] + 10, br_bot[1] + 5),
        (tr[0] + 11, tr[1] + 7),
        (tr[0], tr[1]),
        (br_bot[0], br_bot[1]),
        (bl_bot[0], bl_bot[1]),
    ]
    hatch_polygon(draw, shadow_poly, spacing=7.5, angle_deg=-48, width=1.5, seed=5001, color=(26, 26, 28, 115))

    # Two subtle wooden front legs tucked neatly under the front apron
    for leg_t, l_seed in ((0.11, 5010), (0.89, 5020)):
        lx = lerp(bl_bot[0], br_bot[0], leg_t)
        ly = lerp(bl_bot[1], br_bot[1], leg_t)
        leg_poly = [
            (lx - 8, ly),
            (lx + 8, ly),
            (lx + 7, ly + 14),
            (lx - 7, ly + 14),
        ]
        draw.polygon([SP(p) for p in leg_poly], fill=(229, 229, 224, 210))
        ink_polygon(draw, leg_poly, width=4.0, wobble=0.6, seed=l_seed, overshoot=0.8)
        hatch_polygon(draw, leg_poly, spacing=5.5, angle_deg=50, width=1.4, seed=l_seed + 5, color=(28, 28, 30, 110))

    # Front tabletop edge + apron
    front_face = [bl, br, br_bot, bl_bot]
    draw.polygon([SP(p) for p in front_face], fill=(229, 229, 224, 215))
    hatch_polygon(draw, front_face, spacing=6.5, angle_deg=58, width=1.4, seed=5030, color=(28, 28, 30, 100))

    # Thin tabletop overhang lip line along front edge
    lip_bl = (bl[0], bl[1] + 7.0)
    lip_br = (br[0], br[1] + 7.0)
    ink_line(draw, lip_bl, lip_br, width=3.2, wobble=0.8, seed=5040)
    ink_polygon(draw, front_face, width=4.8, wobble=1.0, seed=5050, overshoot=1.2)

    # Tabletop surface (translucent paper tint so ruled lines remain subtly visible beneath)
    top_face = [tl, tr, br, bl]
    draw.polygon([SP(p) for p in top_face], fill=(229, 229, 224, 150))

    # Tabletop main outline (bold 5.5px hand-drawn black ink)
    ink_polygon(draw, top_face, width=5.6, wobble=1.2, seed=5100, overshoot=2.0)

    # Subtle inner border / beveled desk trim
    in_pad_x, in_pad_y = 11, 10
    itl = rot_pt(cx - hw + in_pad_x, cy - hh + in_pad_y, cx, cy, angle)
    itr = rot_pt(cx + hw - in_pad_x, cy - hh + in_pad_y, cx, cy, angle)
    ibr = rot_pt(cx + hw - in_pad_x, cy + hh - in_pad_y, cx, cy, angle)
    ibl = rot_pt(cx - hw + in_pad_x, cy + hh - in_pad_y, cx, cy, angle)
    ink_polygon(draw, [itl, itr, ibr, ibl], width=2.2, wobble=0.8, seed=5120, color=INK_SOFT, overshoot=0.5, double_pass=False)

    # Horizontal wooden plank seams along the tabletop length
    for idx, frac in enumerate((-0.22, 0.02, 0.26)):
        py_local = cy + h * frac
        p0 = rot_pt(cx - hw + 6, py_local, cx, cy, angle)
        p1 = rot_pt(cx + hw - 6, py_local, cx, cy, angle)
        ink_line(draw, p0, p1, width=2.6, wobble=1.1, seed=5200 + idx * 31, color=(26, 26, 28, 210), double_pass=False)

    # Organic hand-drawn wood grain lines & a small wood knot
    grain_specs = [
        (-0.36, -0.35, -0.05, 1.0),
        (-0.34, 0.08, 0.40, 0.9),
        (-0.10, -0.40, 0.12, 1.1),
        (-0.12, 0.18, 0.42, 0.8),
        (0.14, -0.38, 0.25, 1.0),
        (0.37, -0.28, 0.35, 1.0),
    ]
    for idx, (yf, x0f, x1f, wob) in enumerate(grain_specs):
        gy = cy + h * yf
        gp0 = rot_pt(cx + w * x0f, gy, cx, cy, angle)
        gp1 = rot_pt(cx + w * x1f, gy, cx, cy, angle)
        ink_line(draw, gp0, gp1, width=1.8, wobble=wob * 1.6, seed=5300 + idx * 23, color=(32, 32, 36, 155), double_pass=False)

    # Small wood knot on tabletop
    k_pt = rot_pt(cx - 48, cy + 16, cx, cy, angle)
    ink_arc(draw, k_pt[0], k_pt[1], 11, 5.5, -15, 345, width=1.8, wobble=0.4, seed=5401, color=(30, 30, 34, 170))
    ink_arc(draw, k_pt[0] + 1, k_pt[1], 5, 2.5, 0, 360, width=1.5, wobble=0.3, seed=5402, color=(30, 30, 34, 160))


def main():
    paper = create_paper_background(WIDTH, HEIGHT, seed=42)

    # 2x supersampled ink layer
    ink_layer_2x = Image.new("RGBA", (WIDTH * SCALE, HEIGHT * SCALE), (0, 0, 0, 0))
    draw = ImageDraw.Draw(ink_layer_2x)

    draw_fortress_top(draw)
    draw_wooden_desk_bottom_left(draw)

    # Downsample ink layer smoothly onto ruled paper
    ink_layer = ink_layer_2x.resize((WIDTH, HEIGHT), Image.Resampling.LANCZOS)
    final_img = Image.alpha_composite(paper, ink_layer).convert("RGB")

    # Save in current directory
    cwd = Path.cwd()
    out_main = cwd / "Page_Gate_BG.png"
    final_img.save(out_main, format="PNG")
    print(f"Saved: {out_main}")

    # Save copy inside NOTEBOOK/Content/Art/Pages (handle both cwd=NOTEBOOK and cwd=parent)
    candidate_dirs = [
        cwd / "NOTEBOOK" / "Content" / "Art" / "Pages",
        cwd / "Content" / "Art" / "Pages",
    ]
    saved_copies = set()
    for target_dir in candidate_dirs:
        if target_dir.is_dir():
            target_path = target_dir.resolve() / "Page_Gate_BG.png"
            if target_path not in saved_copies and target_path != out_main.resolve():
                final_img.save(target_path, format="PNG")
                saved_copies.add(target_path)
                print(f"Saved copy: {target_path}")


if __name__ == "__main__":
    main()
