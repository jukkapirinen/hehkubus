// =============================================================================
// HehkuBus Enclosure for LILYGO T-A7670E/G + LINTTL3 + 5V Buck Converter
// =============================================================================
// Inspired by the LilySPOT chassis by grinthock (github.com/cantechit/lilyspot),
// licensed under CC BY 4.0 (https://creativecommons.org/licenses/by/4.0/).
//
// Features:
//  - Dedicated bay for LILYGO T-A7670E/G (110.54 x 33.07 mm, 4x M2 standoffs)
//  - Side bay (+32 mm) with flush-recessed zip-tie mounts for LINTTL3 & 5V buck
//  - No GPS antenna pocket (flat lid for easy EVA foam clamping)
//  - 4x M3 captive hex-nut traps (support-free sacrificial bridge)
//  - Drop-in cable exit slot with zip-tie strain-relief bar + u.FL coax notch
//  - Prints 100% support-free in PETG / ABS / ASA (do NOT use PLA in a car!)
// =============================================================================

/* [Export Options] */
// Which part(s) to render: "both", "base", or "lid"
part = "both";

// Set true if you desoldered the 18650 battery holder on the back of T-A7670E
// (true = ~20.4 mm outer height; false = ~29.9 mm outer height)
slim_no_battery_holder = true;

// Include USB-C access cutout on the X=0 end wall of the T-A7670E bay
enable_usbc_cutout = true;

// Include external side zip-tie mounting ears
enable_mounting_ears = true;

/* [Dimensions (mm)] */
wall = 2.4;
floor_t = 3.6;       // Thick enough for 2.0 mm recessed zip-tie channels underneath
lid_t = 2.4;
corner_r = 3.0;
fit_tol = 0.3;

// Bay 1: LILYGO T-A7670E/G (PCB 110.54 x 33.07 mm, M2 holes 105.56 x 27.71 mm)
bay1_len = 112.0;
bay1_w = 34.5;
m2_dx = 105.56;
m2_dy = 27.71;

// Divider & Bay 2: LINTTL3 (55 x 25 mm) + 5V Buck (22 x 17 mm)
divider_t = 2.0;
bay2_w = 32.0;

// Derived inner cavity dimensions
inner_len = bay1_len;
inner_w = bay1_w + divider_t + bay2_w;   // 68.5 mm
standoff_h = slim_no_battery_holder ? 3.5 : 13.5;
inner_h = slim_no_battery_holder ? 16.0 : 25.5;

// M3 Hardware (Hex-Nut Traps)
m3_hole_d = 3.3;
m3_head_d = 6.2;
m3_nut_af = 6.0;      // Across-flats with print clearance (standard M3 nut = 5.5 mm)
m3_nut_h = 2.8;
boss_d = 9.0;
bridge_layer = 0.2;   // Support-free sacrificial bridge above hex nut pocket

$fn = 36;

// Outer footprint
outer_len = inner_len + 2 * wall;
outer_w = inner_w + 2 * wall;
base_h = floor_t + inner_h;

// 4 corner M3 boss centers (placed neatly on corner extensions)
boss_offset = boss_d / 2 - 0.6;
boss_pts = [
    [-boss_offset, -boss_offset],
    [outer_len + boss_offset, -boss_offset],
    [-boss_offset, outer_w + boss_offset],
    [outer_len + boss_offset, outer_w + boss_offset]
];

module rounded_rect(l, w, r) {
    hull() {
        for (x = [r, l - r], y = [r, w - r]) {
            translate([x, y]) circle(r = r);
        }
    }
}

module hex_prism(af, h) {
    // Regular hexagon with across-flats = af
    cylinder(r = af / sqrt(3), h = h, $fn = 6);
}

// Flush-recessed zip-tie slot pair (slots go through floor + recessed channel underneath)
module ziptie_pair_cutout(cx, cy, span_y, slot_l = 5.0, slot_w = 2.2, ch_depth = 1.8) {
    // Two vertical pass-through slots
    for (sy = [-span_y / 2, span_y / 2]) {
        translate([cx - slot_l / 2, cy + sy - slot_w / 2, -0.1])
            cube([slot_l, slot_w, floor_t + 0.2]);
    }
    // Recessed underside channel connecting the two slots so the tie sits flush
    translate([cx - slot_l / 2, cy - span_y / 2 - slot_w / 2, -0.1])
        cube([slot_l, span_y + slot_w, ch_depth + 0.1]);
}

module base_shell() {
    difference() {
        union() {
            // Main outer box
            linear_extrude(height = base_h)
                rounded_rect(outer_len, outer_w, corner_r);

            // 4 corner M3 screw bosses
            for (pt = boss_pts) {
                hull() {
                    translate([pt[0], pt[1], 0])
                        cylinder(d = boss_d, h = base_h);
                    // Blend smoothly into box corner
                    translate([
                        pt[0] < outer_len / 2 ? corner_r : outer_len - corner_r,
                        pt[1] < outer_w / 2 ? corner_r : outer_w - corner_r,
                        0
                    ])
                        cylinder(r = corner_r, h = base_h);
                }
            }

            // Optional external side zip-tie mounting ears
            if (enable_mounting_ears) {
                for (x = [outer_len * 0.28, outer_len * 0.72]) {
                    for (side = [0, 1]) {
                        y0 = side == 0 ? -7.0 : outer_w - 1.0;
                        translate([x - 6.0, y0, 0])
                            cube([12.0, 8.0, 3.6]);
                    }
                }
            }
        }

        // Main inner cavity
        translate([wall, wall, floor_t])
            cube([inner_len, inner_w, inner_h + 1.0]);

        // M3 hex-nut traps + through-holes (with 0.2 mm support-free bridge)
        for (pt = boss_pts) {
            translate([pt[0], pt[1], -0.1])
                hex_prism(m3_nut_af, m3_nut_h + 0.1);
            translate([pt[0], pt[1], m3_nut_h + bridge_layer])
                cylinder(d = m3_hole_d, h = base_h);
        }

        // Mounting ear zip-tie slots
        if (enable_mounting_ears) {
            for (x = [outer_len * 0.28, outer_len * 0.72]) {
                for (side = [0, 1]) {
                    y0 = side == 0 ? -5.0 : outer_w + 2.5;
                    translate([x - 3.5, y0, -0.1])
                        cube([7.0, 2.5, 4.0]);
                }
            }
        }

        // Flush zip-tie mounts in Bay 2 for LINTTL3 (centered at Y = bay1_w + divider_t + bay2_w/2)
        bay2_cy = wall + bay1_w + divider_t + bay2_w / 2;
        // Two zip-tie bands across LINTTL3 (approx X = 20 mm and X = 48 mm)
        ziptie_pair_cutout(wall + 20.0, bay2_cy, 27.0);
        ziptie_pair_cutout(wall + 48.0, bay2_cy, 27.0);

        // Two zip-tie bands across 5V buck converter (approx X = 78 mm and X = 96 mm)
        ziptie_pair_cutout(wall + 78.0, bay2_cy, 21.0);
        ziptie_pair_cutout(wall + 96.0, bay2_cy, 21.0);

        // USB-C cutout on X=0 wall (Bay 1 center)
        if (enable_usbc_cutout) {
            usbc_cy = wall + bay1_w / 2;
            usbc_cz = floor_t + standoff_h + 2.5;
            translate([-0.5, usbc_cy - 6.0, usbc_cz - 3.5])
                cube([wall + 1.0, 12.0, 7.0]);
        }

        // Drop-in main cable exit slot on X=outer_len wall (Bay 2 side: +12V, GND, W-Bus)
        translate([outer_len - wall - 0.5, bay2_cy - 7.0, base_h - 8.5])
            cube([wall + 1.0, 14.0, 9.0]);

        // Drop-in antenna coax notch on X=outer_len wall (Bay 1 side: u.FL Wi-Fi & 4G leads)
        translate([outer_len - wall - 0.5, wall + bay1_w / 2 - 3.5, base_h - 4.5])
            cube([wall + 1.0, 7.0, 5.0]);

        // Strain-relief zip-tie slots right inside the Bay 2 cable exit
        ziptie_pair_cutout(wall + inner_len - 5.5, bay2_cy, 16.0, slot_l = 4.0, slot_w = 2.0);
    }

    // Internal Bay 1 / Bay 2 divider wall (with wire pass-through cutout in middle)
    div_y = wall + bay1_w;
    difference() {
        translate([wall, div_y, floor_t])
            cube([inner_len, divider_t, min(inner_h - 2.0, 9.0)]);
        // Wire pass-through slots between T-A7670E and LINTTL3 / 5V buck
        translate([wall + 24.0, div_y - 0.5, floor_t + 1.5])
            cube([24.0, divider_t + 1.0, 10.0]);
        translate([wall + 74.0, div_y - 0.5, floor_t + 1.5])
            cube([20.0, divider_t + 1.0, 10.0]);
    }

    // 4x M2 standoffs for LILYGO T-A7670E/G in Bay 1
    b1_cx = wall + bay1_len / 2;
    b1_cy = wall + bay1_w / 2;
    for (sx = [-m2_dx / 2, m2_dx / 2], sy = [-m2_dy / 2, m2_dy / 2]) {
        translate([b1_cx + sx, b1_cy + sy, floor_t]) {
            difference() {
                cylinder(d = 5.0, h = standoff_h);
                translate([0, 0, -0.1])
                    cylinder(d = 1.8, h = standoff_h + 0.2);
            }
        }
    }

    // Low 2.0 mm support rails in Bay 2 so LINTTL3 & buck solder joints stay clear of floor
    bay2_cy2 = wall + bay1_w + divider_t + bay2_w / 2;
    for (ry = [-10.0, 10.0]) {
        translate([wall + 8.0, bay2_cy2 + ry - 1.0, floor_t])
            cube([52.0, 2.0, 2.0]);
    }
    for (ry = [-7.0, 7.0]) {
        translate([wall + 72.0, bay2_cy2 + ry - 1.0, floor_t])
            cube([30.0, 2.0, 2.0]);
    }
}

module flat_lid() {
    difference() {
        union() {
            // Flat lid plate (no GPS pocket — stick 3 mm EVA foam strip inside if desired)
            linear_extrude(height = lid_t)
                rounded_rect(outer_len, outer_w, corner_r);

            // 4 corner M3 screw ears matching base bosses
            for (pt = boss_pts) {
                hull() {
                    translate([pt[0], pt[1], 0])
                        cylinder(d = boss_d, h = lid_t);
                    translate([
                        pt[0] < outer_len / 2 ? corner_r : outer_len - corner_r,
                        pt[1] < outer_w / 2 ? corner_r : outer_w - corner_r,
                        0
                    ])
                        cylinder(r = corner_r, h = lid_t);
                }
            }

            // Inner alignment lip (keeps lid centered & dust-resistant)
            lip_h = 1.6;
            lip_t = 1.6;
            translate([wall + fit_tol, wall + fit_tol, lid_t]) {
                difference() {
                    cube([inner_len - 2 * fit_tol, inner_w - 2 * fit_tol, lip_h]);
                    translate([lip_t, lip_t, -0.1])
                        cube([
                            inner_len - 2 * (fit_tol + lip_t),
                            inner_w - 2 * (fit_tol + lip_t),
                            lip_h + 0.2
                        ]);
                    // Clear the drop-in cable & antenna slots on X=inner_len edge
                    translate([inner_len - 2 * fit_tol - lip_t - 0.5, -0.5, -0.1])
                        cube([lip_t + 1.0, inner_w + 1.0, lip_h + 0.2]);
                }
            }
        }

        // M3 clearance holes + shallow socket-cap counterbores (printed upside-down, lid face on bed)
        for (pt = boss_pts) {
            translate([pt[0], pt[1], -0.1])
                cylinder(d = m3_hole_d, h = lid_t + 0.5);
            translate([pt[0], pt[1], -0.1])
                cylinder(d = m3_head_d, h = 1.0);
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
    translate([0, outer_w + 18.0, 0])
        flat_lid();
}

echo(str("Outer box: ", outer_len, " x ", outer_w, " x ", base_h + lid_t, " mm (slim=", slim_no_battery_holder, ")"));
echo(str("Recommended M3 screw length: M3 x ", ceil(base_h + lid_t - 1.5), " mm"));
