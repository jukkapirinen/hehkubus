// =============================================================================
// HehkuBus Enclosure for LILYGO T-A7670E/G R2 + LINTTL3 + 5V Buck Converter
// =============================================================================
//
// Design highlights:
//  - 100% SOLID, FLAT bottom (zero cutouts underneath -> max 3M VHB adhesion)
//  - Clean, flush rectangular automotive enclosure (no external ears, beveled
//    top/bottom edges, 5 mm corner radius)
//  - 4x internal corner M3 captive hex-nut traps (support-free 45-deg ceiling)
//  - Default height fits LILYGO T-A7670E/G R2 WITH 18650 battery holder
//    (toggle slim_no_battery_holder = true if you desolder the holder later)
//  - Snug 2.4 mm-thick drop-in cradle pockets for LINTTL3 & 5V buck (no fragile
//    loops; boards drop straight in + lid EVA foam keeps them rattle-free)
//  - Single clean 8 mm drop-in cable port (+12V, GND, W-Bus) with a solid
//    vertical zip-tie anchor pillar; antennas tape inside the flat PETG lid
//  - Clean pill-shaped long-side USB-C cutout & side vents
//  - Prints 100% support-free in PETG / ABS / ASA (do NOT use PLA in a car!)
// =============================================================================

/* [Export Options] */
// Which part(s) to render: "both", "base", or "lid"
part = "both";

// Keep false to fit the stock 18650 battery holder (~30.7 mm tall).
// Set true only if you desoldered the 18650 holder (~20.7 mm tall).
slim_no_battery_holder = false;

// Toggle subtle side ventilation slots, USB-C cutout, and recessed lid text
enable_vents = true;
enable_usbc_cutout = true;
enable_lid_label = true;

// Distance (mm) from the ESP32 antenna short end of T-A7670E R2 to USB-C center
// (Verify with a ruler when your R2 board arrives — easy 1-number tweak!)
usbc_x_from_ant_end = 63.0;

/* [Dimensions (mm)] */
wall = 2.6;
floor_t = 2.6;         // 100% solid flat bottom (no under-floor cutouts!)
lid_t = 2.6;
corner_r = 5.0;        // Smooth injection-molded look
bevel = 1.0;           // Subtle 45-deg top/bottom edge chamfer
fit_tol = 0.35;        // Generous PETG FDM play (0.35 mm per side -> lid drops on cleanly)

// Bay 1: LILYGO T-A7670E/G (PCB 110.54 x 33.07 mm, M2 holes 105.56 x 27.71 mm)
pcb_len = 110.54;
pcb_w = 33.07;
m2_dx = 105.56;
m2_dy = 27.71;

// Bay 2 drop-in cradle pocket sizes (add ~0.6 mm print clearance automatically)
linttl_len = 43.0;     // Measured LINTTL3: 43 x 20 x 12 mm
linttl_w = 20.0;
buck_len = 17.0;       // Measured 5V buck: 17 x 12 x 4 mm
buck_w = 12.0;
pocket_tol = 0.6;
pocket_wall = 2.4;
pocket_h = 8.5;

inner_len = 126.0;     // Clears internal corner M3 bosses at both ends
bay1_w = 35.0;         // Y = 0..35.0 mm (PCB sits flush near Y=0 for long-side USB-C)
divider_t = 2.0;
bay2_w = 27.0;         // Y = 37.0..64.0 mm (snug fit for 43x20 LINTTL3 + 17x12 buck)
inner_w = bay1_w + divider_t + bay2_w;   // 64.0 mm

standoff_h = slim_no_battery_holder ? 3.5 : 13.5;
inner_h = slim_no_battery_holder ? 15.5 : 25.5;

// Internal corner M3 hardware (captive hex-nut traps)
m3_hole_d = 3.3;
m3_head_d = 6.2;
m3_head_depth = 1.2;
m3_nut_af = 6.0;       // Standard M3 nut = 5.5 mm across flats (+0.5 mm clearance)
m3_nut_h = 2.8;
boss_d = 9.0;
boss_inset = 5.6;

// Single stepped split-seam circular port on X=outer_len wall (+12V, GND, W-Bus)
main_cable_d = 8.0;
clamp_cheek = 3.0;     // Thick side cheeks on lid counterpart so it never snaps
clamp_overlap = 1.5;   // Lid cheeks interlock 1.5 mm past the circle centerline
clamp_w = main_cable_d + 2 * clamp_cheek;  // 14.0 mm stepped pocket width

$fn = 40;

outer_len = inner_len + 2 * wall;        // 131.2 mm
outer_w = inner_w + 2 * wall;            // 77.2 mm
base_h = floor_t + inner_h;              // 28.1 mm (stock) / 18.1 mm (slim)

boss_pts = [
    [boss_inset, boss_inset],
    [outer_len - boss_inset, boss_inset],
    [boss_inset, outer_w - boss_inset],
    [outer_len - boss_inset, outer_w - boss_inset]
];

// =============================================================================
// Helper Primitives
// =============================================================================
module rounded_rect(l, w, r) {
    hull() {
        for (x = [r, l - r], y = [r, w - r]) {
            translate([x, y]) circle(r = r);
        }
    }
}

module beveled_box(l, w, h, r, bev_bottom = true, bev_top = false) {
    hull() {
        if (bev_bottom) {
            translate([bevel, bevel, 0])
                linear_extrude(height = 0.01)
                    rounded_rect(l - 2 * bevel, w - 2 * bevel, max(1.0, r - bevel));
            translate([0, 0, bevel])
                linear_extrude(height = 0.01)
                    rounded_rect(l, w, r);
        } else {
            linear_extrude(height = 0.01)
                rounded_rect(l, w, r);
        }

        if (bev_top) {
            translate([0, 0, h - bevel])
                linear_extrude(height = 0.01)
                    rounded_rect(l, w, r);
            translate([bevel, bevel, h - 0.01])
                linear_extrude(height = 0.01)
                    rounded_rect(l - 2 * bevel, w - 2 * bevel, max(1.0, r - bevel));
        } else {
            translate([0, 0, h - 0.01])
                linear_extrude(height = 0.01)
                    rounded_rect(l, w, r);
        }
    }
}

module hex_prism(af, h) {
    cylinder(r = af / sqrt(3), h = h, $fn = 6);
}

// Clean pill/stadium slot oriented along X, cutting through Y wall
module stadium_slot_y(len, h, depth) {
    r = h / 2;
    rotate([-90, 0, 0])
        hull() {
            translate([-(len / 2 - r), 0, 0]) cylinder(r = r, h = depth);
            translate([ (len / 2 - r), 0, 0]) cylinder(r = r, h = depth);
        }
}

// Drop-in cradle pocket sitting on the solid flat floor (open short ends for wires/terminals)
module dropin_cradle(cx, cy, pcb_l, pcb_w, rail_h = 2.5) {
    in_l = pcb_l + pocket_tol;
    in_w = pcb_w + pocket_tol;
    out_l = in_l + 2 * pocket_wall;
    out_w = in_w + 2 * pocket_wall;
    end_opening_w = in_w - 6.0;   // Leaves 3 mm corner stops on each end while opening terminals/wires

    translate([cx, cy, floor_t]) {
        // Outer cradle walls with open short-end cutouts
        difference() {
            translate([-out_l / 2, -out_w / 2, 0])
                cube([out_l, out_w, pocket_h]);
            translate([-in_l / 2, -in_w / 2, -0.1])
                cube([in_l, in_w, pocket_h + 0.2]);
            // Open both short ends above rail_h so screw terminals & wires pass straight out
            translate([-out_l / 2 - 0.5, -end_opening_w / 2, rail_h])
                cube([out_l + 1.0, end_opening_w, pocket_h]);
        }
        // Two 2.5 mm support rails so underside solder pins stay clear of floor
        for (ry = [-in_w / 2 + 2.5, in_w / 2 - 2.5]) {
            translate([-in_l / 2, ry - 1.2, 0])
                cube([in_l, 2.4, rail_h]);
        }
    }
}

// =============================================================================
// Base Shell
// =============================================================================
module base_shell() {
    pcb_x0 = wall + (inner_len - pcb_len) / 2;
    pcb_cx = pcb_x0 + pcb_len / 2;
    pcb_cy = wall + 0.8 + pcb_w / 2;
    bay2_cy = wall + bay1_w + divider_t + bay2_w / 2;

    difference() {
        union() {
            // Sleek beveled outer shell (100% solid flat bottom, zero external ears)
            difference() {
                beveled_box(outer_len, outer_w, base_h, corner_r, bev_bottom = true, bev_top = false);
                translate([wall, wall, floor_t])
                    linear_extrude(height = inner_h + 1.0)
                        rounded_rect(inner_len, inner_w, max(1.5, corner_r - wall));
            }

            // 4x internal corner M3 screw bosses
            for (pt = boss_pts) {
                hull() {
                    translate([pt[0], pt[1], 0])
                        cylinder(d = boss_d, h = base_h);
                    translate([
                        pt[0] < outer_len / 2 ? wall : outer_len - wall - 1.5,
                        pt[1] < outer_w / 2 ? wall : outer_w - wall - 1.5,
                        0
                    ])
                        cube([1.5, 1.5, base_h]);
                }
            }
        }

        // Captive M3 hex-nut traps with 45-deg self-supporting ceiling (no sacrificial layer)
        nut_corner_d = (2 * m3_nut_af) / sqrt(3);
        taper_h = (nut_corner_d - m3_hole_d) / 2;
        for (pt = boss_pts) {
            translate([pt[0], pt[1], -0.1])
                hex_prism(m3_nut_af, m3_nut_h + 0.1);
            translate([pt[0], pt[1], m3_nut_h - 0.01])
                cylinder(d1 = nut_corner_d, d2 = m3_hole_d, h = taper_h + 0.02);
            translate([pt[0], pt[1], m3_nut_h + taper_h])
                cylinder(d = m3_hole_d, h = base_h);
        }

        // Clean recessed USB-C pill cutout on Y=0 LONG outer wall (T-A7670E R2)
        if (enable_usbc_cutout) {
            usbc_x = pcb_x0 + usbc_x_from_ant_end;
            usbc_z = floor_t + standoff_h + 2.6;
            translate([usbc_x, -0.5, usbc_z])
                stadium_slot_y(10.5, 4.8, wall + 1.0);
            translate([usbc_x, -0.1, usbc_z])
                stadium_slot_y(13.0, 7.2, 1.0);
        }

        // Single stepped split-seam circular cable exit port on X=outer_len wall (+12V, GND, W-Bus)
        // Circle center is 4 mm below rim; stepped pocket goes 1.5 mm past center so lid interlocks cleanly!
        translate([outer_len - wall - 0.5, bay2_cy, base_h - main_cable_d / 2])
            rotate([0, 90, 0])
                cylinder(d = main_cable_d, h = wall + 1.0);
        // Stepped pocket (14 mm wide, 5.5 mm deep = 4.0 mm to center + 1.5 mm interlock overlap)
        translate([outer_len - wall - 0.5, bay2_cy - clamp_w / 2, base_h - main_cable_d / 2 - clamp_overlap])
            cube([wall + 1.0, clamp_w, main_cable_d / 2 + clamp_overlap + 0.5]);

        // Clean pill-shaped side vent slots on Bay 2 outer wall (Y = outer_w)
        if (enable_vents) {
            vent_z = base_h - 6.5;
            for (vx = [26, 38, 50, 62, 74, 86, 98]) {
                translate([wall + vx, outer_w - wall - 0.5, vent_z])
                    stadium_slot_y(7.0, 2.2, wall + 1.0);
            }
        }
    }

    // Internal Bay 1 / Bay 2 divider wall (open-top U-notches for easy wire routing)
    div_y = wall + bay1_w;
    difference() {
        translate([wall + 8.0, div_y, floor_t])
            cube([inner_len - 16.0, divider_t, min(inner_h - 3.0, 9.0)]);
        translate([wall + 24.0, div_y - 0.5, floor_t + 2.0])
            cube([28.0, divider_t + 1.0, 12.0]);
        translate([wall + 78.0, div_y - 0.5, floor_t + 2.0])
            cube([24.0, divider_t + 1.0, 12.0]);
    }

    // 4x M2 standoffs for LILYGO T-A7670E/G in Bay 1
    for (sx = [-m2_dx / 2, m2_dx / 2], sy = [-m2_dy / 2, m2_dy / 2]) {
        translate([pcb_cx + sx, pcb_cy + sy, floor_t]) {
            difference() {
                cylinder(d = 5.0, h = standoff_h);
                translate([0, 0, -0.1])
                    cylinder(d = 1.8, h = standoff_h + 0.2);
            }
        }
    }

    // Snug drop-in cradle pockets in Bay 2 (100% solid bottom, zero fragile loops!)
    // LINTTL3 (43 x 20 mm) centered at X = 38 mm (cradle spans X = 13.8..62.2 mm)
    dropin_cradle(wall + 38.0, bay2_cy, linttl_len, linttl_w);

    // 5V buck converter (17 x 12 mm) centered at X = 82 mm (cradle spans X = 70.8..93.2 mm)
    dropin_cradle(wall + 82.0, bay2_cy, buck_len, buck_w);

    // Solid vertical zip-tie anchor pillar right beside the 8 mm main cable port
    translate([wall + inner_len - 12.0, bay2_cy - 8.5, floor_t])
        cylinder(d = 6.0, h = 12.0);
}

// =============================================================================
// Flush Beveled Lid (prints face-down, 100% support-free)
// =============================================================================
module flat_lid() {
    bay2_cy = wall + bay1_w + divider_t + bay2_w / 2;
    // Lid prints face-down and flips 180 deg around the X-axis onto the base,
    // so Y mirrors to (outer_w - bay2_cy) while X stays aligned!
    lid_cable_y = outer_w - bay2_cy;
    lip_h = 2.0;
    lip_t = 1.6;
    cb_taper_h = (m3_head_d - m3_hole_d) / 2;

    difference() {
        union() {
            beveled_box(outer_len, outer_w, lid_t, corner_r, bev_bottom = true, bev_top = false);

            // Inner alignment lip (notched around the 4 internal corner bosses + cable port)
            translate([wall + fit_tol, wall + fit_tol, lid_t]) {
                difference() {
                    linear_extrude(height = lip_h)
                        rounded_rect(inner_len - 2 * fit_tol, inner_w - 2 * fit_tol, max(1.2, corner_r - wall));
                    translate([lip_t, lip_t, -0.1])
                        linear_extrude(height = lip_h + 0.2)
                            rounded_rect(
                                inner_len - 2 * (fit_tol + lip_t),
                                inner_w - 2 * (fit_tol + lip_t),
                                max(1.0, corner_r - wall - lip_t)
                            );
                    for (pt = boss_pts) {
                        translate([pt[0] - (wall + fit_tol), pt[1] - (wall + fit_tol), -0.1])
                            cylinder(d = boss_d + 1.6, h = lip_h + 0.2);
                    }
                    translate([inner_len - 2 * fit_tol - lip_t - 0.5, lid_cable_y - (wall + fit_tol) - clamp_w / 2 - 0.5, -0.1])
                        cube([lip_t + 1.0, clamp_w + 1.0, lip_h + 0.2]);
                }
            }

            // Sturdy lid interlocking cable counterpart (4.2 mm thick in X, 2.65 mm side cheeks)
            // Extends 1.5 mm past the circle centerline (with 0.35 mm play in X/Y/Z so lid seats flush!)
            clamp_depth_x = wall + lip_t;
            clamp_lid_w = clamp_w - 2 * fit_tol;          // 0.35 mm side play on each cheek
            clamp_h = main_cable_d / 2 + clamp_overlap - fit_tol;  // 5.15 mm (0.35 mm Z play)
            difference() {
                translate([outer_len - clamp_depth_x, lid_cable_y - clamp_lid_w / 2, lid_t])
                    cube([clamp_depth_x, clamp_lid_w, clamp_h]);
                // Upper semicircle of 8 mm hole + straight clearance down to cheek tips
                translate([outer_len - clamp_depth_x - 0.5, lid_cable_y, lid_t + main_cable_d / 2])
                    rotate([0, 90, 0])
                        cylinder(d = main_cable_d, h = clamp_depth_x + 1.0);
                translate([outer_len - clamp_depth_x - 0.5, lid_cable_y - main_cable_d / 2, lid_t + main_cable_d / 2])
                    cube([clamp_depth_x + 1.0, main_cable_d, clamp_overlap + 0.5]);
            }
        }

        // M3 clearance holes + 45-deg counterbore transition
        for (pt = boss_pts) {
            translate([pt[0], pt[1], -0.1])
                cylinder(d = m3_head_d, h = m3_head_depth + 0.1);
            translate([pt[0], pt[1], m3_head_depth - 0.01])
                cylinder(d1 = m3_head_d, d2 = m3_hole_d, h = cb_taper_h + 0.02);
            translate([pt[0], pt[1], m3_head_depth + cb_taper_h])
                cylinder(d = m3_hole_d, h = lid_t + lip_h);
        }

        // Subtle recessed label on outer lid face (mirrored in Y so it reads right-side-up after X-flip)
        if (enable_lid_label) {
            translate([outer_len / 2, outer_w / 2, -0.05])
                mirror([0, 1, 0])
                    linear_extrude(height = 0.45)
                        text("HEHKUBUS", size = 7.5, font = "Liberation Sans:style=Bold",
                             halign = "center", valign = "center");
        }
    }
}

// =============================================================================
// Render
// =============================================================================
if (part == "base") {
    base_shell();
} else if (part == "lid") {
    flat_lid();
} else {
    base_shell();
    translate([0, outer_w + 14.0, 0])
        flat_lid();
}

echo(str("Outer box: ", outer_len, " x ", outer_w, " x ", base_h + lid_t, " mm (slim=", slim_no_battery_holder, ")"));
echo(str("Recommended M3 screw length: M3 x ", ceil(base_h + lid_t - 2.0), " mm"));
