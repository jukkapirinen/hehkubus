// =============================================================================
// HehkuBus Enclosure for LILYGO T-A7670E/G R2 + LINTTL3 + 5V Buck Converter
// =============================================================================
//
// Design highlights:
//  - Sleek 2-part automotive clamshell (2.0 mm walls, 100% solid flat bottom
//    for 3M VHB adhesive, 5 mm rounded corners, 1 mm top/bottom bevels)
//  - True split-seam 8 mm circular cable port: 4 mm semicircle in base rim +
//    4 mm semicircle in lid skirt (meets cleanly at the middle, zero fragile tabs)
//  - 2.0 mm overlapping inner alignment lip with 0.35 mm PETG fit play
//  - 4x internal corner M3 captive hex-nut traps (45-deg self-supporting ceiling)
//  - Default height fits LILYGO T-A7670E/G R2 WITH 18650 battery holder
//    (toggle slim_no_battery_holder = true if you desolder the holder later)
//  - Snug drop-in cradle pockets for LINTTL3 (43x20) & 5V buck (17x12) + solid
//    6 mm vertical zip-tie pillar inside the cable port
//  - Long-side pill USB-C cutout (R2) + subtle side vents; antennas tape inside lid
//  - Prints 100% support-free in PETG / ABS / ASA (do NOT use PLA in a car!)
// =============================================================================

/* [Export Options] */
// Which part(s) to render: "both", "base", or "lid"
part = "both";

// Keep false to fit the stock 18650 battery holder (~29.9 mm tall).
// Set true only if you desoldered the 18650 holder (~19.9 mm tall).
slim_no_battery_holder = false;

// Toggle subtle side ventilation slots, USB-C cutout, and recessed lid text
enable_vents = true;
enable_usbc_cutout = true;
enable_lid_label = true;

// Distance (mm) from the ESP32 antenna short end of T-A7670E R2 to USB-C center
// (Verify with a ruler when your R2 board arrives — easy 1-number tweak!)
usbc_x_from_ant_end = 63.0;

/* [Dimensions (mm)] */
wall = 2.0;            // Sleek 2.0 mm outer walls (5 perimeters @ 0.4 mm nozzle)
floor_t = 2.2;         // 100% solid flat bottom
lid_t = 2.2;
lid_skirt_h = 4.0;     // Outer lid skirt height (holds upper half of 8 mm cable port)
lip_overlap = 2.0;     // Inner alignment lip overlap into base (1.5-2.0 mm)
lip_t = 1.4;
corner_r = 5.0;        // Smooth injection-molded look
bevel = 1.0;           // Subtle 45-deg top/bottom edge chamfer
fit_tol = 0.35;        // Generous PETG FDM play per side

// Bay 1: LILYGO T-A7670E/G (PCB 110.54 x 33.07 mm, M2 holes 105.56 x 27.71 mm)
pcb_len = 110.54;
pcb_w = 33.07;
m2_dx = 105.56;
m2_dy = 27.71;

// Bay 2 drop-in cradle pocket sizes (add 0.6 mm print clearance automatically)
linttl_len = 43.0;     // Measured LINTTL3: 43 x 20 x 12 mm
linttl_w = 20.0;
buck_len = 17.0;       // Measured 5V buck: 17 x 12 x 4 mm
buck_w = 12.0;
pocket_tol = 0.6;
pocket_wall = 2.0;
pocket_h = 8.5;

inner_len = 126.0;     // Clears internal corner M3 bosses at both ends
bay1_w = 35.0;         // Y = 0..35.0 mm (PCB sits flush near Y=0 for long-side USB-C)
divider_t = 1.8;
bay2_w = 27.0;         // Y = 36.8..63.8 mm (snug fit for 43x20 LINTTL3 + 17x12 buck)
inner_w = bay1_w + divider_t + bay2_w;   // 63.8 mm

standoff_h = slim_no_battery_holder ? 3.5 : 13.5;
inner_h = slim_no_battery_holder ? 15.5 : 25.5;

// Internal corner M3 hardware (captive hex-nut traps)
m3_hole_d = 3.3;
m3_head_d = 6.2;
m3_head_depth = 1.2;
m3_nut_af = 6.0;       // Standard M3 nut = 5.5 mm across flats (+0.5 mm clearance)
m3_nut_h = 2.8;
boss_d = 8.6;
boss_inset = 5.2;

// True split-seam circular cable port on X=outer_len wall (+12V, GND, W-Bus)
main_cable_d = 8.0;    // 4 mm half-circle in base rim + 4 mm half-circle in lid skirt

$fn = 40;

outer_len = inner_len + 2 * wall;        // 130.0 mm
outer_w = inner_w + 2 * wall;            // 67.8 mm
base_h = floor_t + inner_h - lid_skirt_h;// 23.7 mm (stock) / 13.7 mm (slim)
lid_total_h = lid_t + lid_skirt_h;       // 6.2 mm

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
                linear_extrude(height = 0.1, convexity = 10)
                    rounded_rect(l - 2 * bevel, w - 2 * bevel, max(1.0, r - bevel));
            translate([0, 0, bevel])
                linear_extrude(height = 0.1, convexity = 10)
                    rounded_rect(l, w, r);
        } else {
            linear_extrude(height = 0.1, convexity = 10)
                rounded_rect(l, w, r);
        }

        if (bev_top) {
            translate([0, 0, h - bevel - 0.1])
                linear_extrude(height = 0.1, convexity = 10)
                    rounded_rect(l, w, r);
            translate([bevel, bevel, h - 0.1])
                linear_extrude(height = 0.1, convexity = 10)
                    rounded_rect(l - 2 * bevel, w - 2 * bevel, max(1.0, r - bevel));
        } else {
            translate([0, 0, h - 0.1])
                linear_extrude(height = 0.1, convexity = 10)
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

// 4x internal corner M3 boss pillars (shared by base & lid so they mate flush!)
module corner_bosses(h) {
    for (pt = boss_pts) {
        hull() {
            translate([pt[0], pt[1], 0])
                cylinder(d = boss_d, h = h);
            translate([
                pt[0] < outer_len / 2 ? wall : outer_len - wall - 1.5,
                pt[1] < outer_w / 2 ? wall : outer_w - wall - 1.5,
                0
            ])
                cube([1.5, 1.5, h]);
        }
    }
}

// Drop-in cradle pocket sitting on the solid flat floor (open short ends for wires/terminals)
module dropin_cradle(cx, cy, pcb_l, pcb_w, rail_h = 2.5) {
    in_l = pcb_l + pocket_tol;
    in_w = pcb_w + pocket_tol;
    out_l = in_l + 2 * pocket_wall;
    out_w = in_w + 2 * pocket_wall;
    end_opening_w = in_w - 5.5;

    translate([cx, cy, floor_t]) {
        difference() {
            translate([-out_l / 2, -out_w / 2, 0])
                cube([out_l, out_w, pocket_h]);
            translate([-in_l / 2, -in_w / 2, -0.1])
                cube([in_l, in_w, pocket_h + 0.2]);
            translate([-out_l / 2 - 0.5, -end_opening_w / 2, rail_h])
                cube([out_l + 1.0, end_opening_w, pocket_h]);
        }
        for (ry = [-in_w / 2 + 2.2, in_w / 2 - 2.2]) {
            translate([-in_l / 2, ry - 1.1, 0])
                cube([in_l, 2.2, rail_h]);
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
    nut_corner_d = (2 * m3_nut_af) / sqrt(3);
    taper_h = (nut_corner_d - m3_hole_d) / 2;

    difference() {
        union() {
            // Outer hollow shell
            difference() {
                beveled_box(outer_len, outer_w, base_h, corner_r, bev_bottom = true, bev_top = false);
                translate([wall, wall, floor_t])
                    linear_extrude(height = base_h + 1.0, convexity = 10)
                        rounded_rect(inner_len, inner_w, max(1.5, corner_r - wall));
            }
            corner_bosses(base_h);
        }

        // Captive M3 hex-nut traps with 45-deg self-supporting ceiling
        for (pt = boss_pts) {
            translate([pt[0], pt[1], -0.1])
                hex_prism(m3_nut_af, m3_nut_h + 0.1);
            translate([pt[0], pt[1], m3_nut_h - 0.05])
                cylinder(d1 = nut_corner_d, d2 = m3_hole_d, h = taper_h + 0.1);
            translate([pt[0], pt[1], m3_nut_h + taper_h])
                cylinder(d = m3_hole_d, h = base_h + 1.0);
        }

        // Clean recessed USB-C pill cutout on Y=0 LONG outer wall (T-A7670E R2)
        if (enable_usbc_cutout) {
            usbc_x = pcb_x0 + usbc_x_from_ant_end;
            usbc_z = floor_t + standoff_h + 2.6;
            translate([usbc_x, -0.5, usbc_z])
                stadium_slot_y(10.5, 4.8, wall + 1.0);
            translate([usbc_x, -0.1, usbc_z])
                stadium_slot_y(13.0, 7.2, 0.8);
        }

        // Lower half-circle (4 mm deep) of the 8 mm split-seam cable port on X=outer_len rim
        translate([outer_len - wall - 0.5, bay2_cy, base_h])
            rotate([0, 90, 0])
                cylinder(d = main_cable_d, h = wall + 1.0);

        // Clean pill-shaped side vent slots on Bay 2 outer wall (Y = outer_w)
        if (enable_vents) {
            vent_z = base_h - 5.0;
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
            cube([inner_len - 16.0, divider_t, min(base_h - floor_t - 3.0, 9.0)]);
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

    // Snug drop-in cradle pockets in Bay 2 (100% solid flat bottom!)
    dropin_cradle(wall + 38.0, bay2_cy, linttl_len, linttl_w);
    dropin_cradle(wall + 82.0, bay2_cy, buck_len, buck_w);

    // Solid vertical 6 mm zip-tie anchor pillar right inside the 8 mm cable port
    translate([wall + inner_len - 12.0, bay2_cy - 8.5, floor_t])
        cylinder(d = 6.0, h = 11.0);
}

// =============================================================================
// Skirted Clamshell Lid (prints face-down, 100% support-free)
// =============================================================================
module flat_lid() {
    bay2_cy = wall + bay1_w + divider_t + bay2_w / 2;
    // Lid prints face-down and flips 180 deg around X-axis onto base -> Y mirrors!
    lid_cable_y = outer_w - bay2_cy;
    cb_taper_h = (m3_head_d - m3_hole_d) / 2;
    corner_clear = boss_inset + boss_d / 2 + 1.2 - (wall + fit_tol);

    difference() {
        union() {
            // Outer lid cap + 4.0 mm skirt wall (matches base outer wall flush!)
            difference() {
                beveled_box(outer_len, outer_w, lid_total_h, corner_r, bev_bottom = true, bev_top = false);
                translate([wall, wall, lid_t])
                    linear_extrude(height = lid_skirt_h + 1.0, convexity = 10)
                        rounded_rect(inner_len, inner_w, max(1.5, corner_r - wall));
            }

            // 4x internal corner M3 bosses flush with lid skirt rim (mate directly onto base bosses)
            corner_bosses(lid_total_h);

            // Inner alignment lip: fused solidly to outer skirt below lid_total_h (ZERO gap!),
            // then steps inward by fit_tol (0.35 mm play) for the 2.0 mm tongue that enters the base!
            // 1) Solid fused backing rib (z = lid_t .. lid_total_h)
            translate([wall - 0.2, wall - 0.2, lid_t]) {
                difference() {
                    linear_extrude(height = lid_skirt_h, convexity = 10)
                        rounded_rect(inner_len + 0.4, inner_w + 0.4, max(1.2, corner_r - wall + 0.2));
                    translate([0.2 + fit_tol + lip_t, 0.2 + fit_tol + lip_t, -0.1])
                        linear_extrude(height = lid_skirt_h + 0.2, convexity = 10)
                            rounded_rect(
                                inner_len - 2 * (fit_tol + lip_t),
                                inner_w - 2 * (fit_tol + lip_t),
                                max(1.0, corner_r - wall - lip_t)
                            );
                    for (cx = [-0.5, inner_len + 0.4 - corner_clear - fit_tol - 0.2],
                         cy = [-0.5, inner_w + 0.4 - corner_clear - fit_tol - 0.2]) {
                        translate([cx, cy, -0.1])
                            cube([corner_clear + fit_tol + 0.7, corner_clear + fit_tol + 0.7, lid_skirt_h + 0.2]);
                    }
                    translate([inner_len + 0.4 - (0.2 + fit_tol + lip_t) - 0.5, -0.5, -0.1])
                        cube([fit_tol + lip_t + 1.2, lid_cable_y - (wall - 0.2) + main_cable_d / 2 + 2.5, lid_skirt_h + 0.2]);
                }
            }
            // 2) Inset 2.0 mm alignment tongue (z = lid_total_h - 0.2 .. lid_total_h + lip_overlap)
            translate([wall + fit_tol, wall + fit_tol, lid_total_h - 0.2]) {
                difference() {
                    linear_extrude(height = lip_overlap + 0.2, convexity = 10)
                        rounded_rect(inner_len - 2 * fit_tol, inner_w - 2 * fit_tol, max(1.2, corner_r - wall));
                    translate([lip_t, lip_t, -0.1])
                        linear_extrude(height = lip_overlap + 0.4, convexity = 10)
                            rounded_rect(
                                inner_len - 2 * (fit_tol + lip_t),
                                inner_w - 2 * (fit_tol + lip_t),
                                max(1.0, corner_r - wall - lip_t)
                            );
                    // Clear 4 internal corner M3 bosses cleanly (square cutouts -> zero triangular slivers!)
                    for (cx = [-0.5, inner_len - 2 * fit_tol - corner_clear],
                         cy = [-0.5, inner_w - 2 * fit_tol - corner_clear]) {
                        translate([cx, cy, -0.1])
                            cube([corner_clear + 0.5, corner_clear + 0.5, lip_overlap + 0.4]);
                    }
                    // Clear the 8 mm cable port cleanly all the way to the adjacent corner cutout (zero slivers!)
                    translate([inner_len - 2 * fit_tol - lip_t - 0.5, -0.5, -0.1])
                        cube([lip_t + 1.0, lid_cable_y - (wall + fit_tol) + main_cable_d / 2 + 2.5, lip_overlap + 0.4]);
                }
            }
        }

        // Upper half-circle (4 mm deep) of the 8 mm split-seam cable port on X=outer_len rim
        translate([outer_len - wall - 0.5, lid_cable_y, lid_total_h])
            rotate([0, 90, 0])
                cylinder(d = main_cable_d, h = wall + 1.0);

        // M3 clearance holes + 45-deg counterbore transition
        for (pt = boss_pts) {
            translate([pt[0], pt[1], -0.1])
                cylinder(d = m3_head_d, h = m3_head_depth + 0.1);
            translate([pt[0], pt[1], m3_head_depth - 0.01])
                cylinder(d1 = m3_head_d, d2 = m3_hole_d, h = cb_taper_h + 0.02);
            translate([pt[0], pt[1], m3_head_depth + cb_taper_h])
                cylinder(d = m3_hole_d, h = lid_total_h + 1.0);
        }

        // Subtle recessed label on outer lid face (reads right-side-up after X-flip)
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

echo(str("Outer box: ", outer_len, " x ", outer_w, " x ", base_h + lid_total_h, " mm (slim=", slim_no_battery_holder, ")"));
echo(str("Recommended M3 screw length: M3 x ", ceil(base_h + lid_total_h - 2.0), " mm"));
