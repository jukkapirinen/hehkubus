// =============================================================================
// HehkuBus Enclosure for LILYGO T-A7670E/G + LINTTL3 + 5V Buck Converter
// =============================================================================
// Inspired by the LilySPOT chassis by grinthock (github.com/cantechit/lilyspot),
// licensed under CC BY 4.0 (https://creativecommons.org/licenses/by/4.0/).
//
// Design highlights:
//  - Clean, flush rectangular automotive enclosure (no external ears; flat base
//    for 3M VHB / adhesive mounting)
//  - 4x internal corner M3 captive hex-nut traps (support-free 0.2 mm bridge)
//  - Default height fits LILYGO T-A7670E/G WITH 18650 battery holder installed
//    (toggle slim_no_battery_holder = true if you desolder the holder later)
//  - Flush-recessed zip-tie mounts for LINTTL3 (55 x 25 mm) & 5V buck
//  - Split-seam circular cable & u.FL coax ports (drop wires in before closing;
//    closes into clean round ports with internal zip-tie strain relief)
//  - Subtle pill-shaped side vent slots + beveled top/bottom edges
//  - Prints 100% support-free in PETG / ABS / ASA (do NOT use PLA in a car!)
// =============================================================================

/* [Export Options] */
// Which part(s) to render: "both", "base", or "lid"
part = "both";

// Keep false to fit the stock 18650 battery holder (~30.5 mm tall).
// Set true only if you desoldered the 18650 holder (~21.0 mm tall).
slim_no_battery_holder = false;

// Toggle subtle side ventilation slots, USB-C cutout, and recessed lid text
enable_vents = true;
enable_usbc_cutout = true;
enable_lid_label = true;

/* [Dimensions (mm)] */
wall = 2.6;
floor_t = 3.6;         // Supports 1.8 mm flush-recessed underside zip-tie channels
lid_t = 2.6;
corner_r = 5.0;        // Smooth injection-molded look
bevel = 1.0;           // Subtle 45-deg top/bottom edge chamfer
fit_tol = 0.25;

// Bay 1: LILYGO T-A7670E/G (PCB 110.54 x 33.07 mm, M2 holes 105.56 x 27.71 mm)
// Shifted +7.5 mm in Y so the front-corner internal M3 bosses sit completely clear
pcb_len = 110.54;
pcb_w = 33.07;
m2_dx = 105.56;
m2_dy = 27.71;

inner_len = 114.0;
bay1_y0 = 7.5;         // Clears front internal corner M3 bosses cleanly
bay1_w = 42.0;         // Y = 0..42.0 mm (PCB sits at Y = 7.5..40.57 mm)
divider_t = 2.0;
bay2_w = 33.0;         // Y = 44.0..77.0 mm (LINTTL3 55x25 + 5V buck 22x17)
inner_w = bay1_w + divider_t + bay2_w;   // 77.0 mm

standoff_h = slim_no_battery_holder ? 3.5 : 13.5;
inner_h = slim_no_battery_holder ? 15.5 : 25.5;

// Internal corner M3 hardware (captive hex-nut traps)
m3_hole_d = 3.3;
m3_head_d = 6.2;
m3_head_depth = 1.2;
m3_nut_af = 6.0;       // Standard M3 nut = 5.5 mm across flats (+0.5 mm clearance)
m3_nut_h = 2.8;
boss_d = 9.0;
boss_inset = 5.6;      // Distance from outer walls to M3 center (fully inside box!)
bridge_layer = 0.2;    // Single-layer sacrificial bridge for support-free printing

// Split-seam circular ports on X=outer_len wall
main_cable_d = 9.0;    // Clean round port for +12V, GND, W-Bus harness
coax_cable_d = 5.0;    // Clean round port for u.FL Wi-Fi & 4G antenna coax

$fn = 40;

outer_len = inner_len + 2 * wall;        // 119.2 mm
outer_w = inner_w + 2 * wall;            // 82.2 mm
base_h = floor_t + inner_h;              // 29.1 mm (stock) / 19.1 mm (slim)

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

// Outer body with subtle bottom or top bevel (prints cleanly with zero supports)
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

// Clean pill/stadium slot oriented along Y, cutting through X wall
module stadium_slot_x(len, h, depth) {
    r = h / 2;
    rotate([0, 90, 0])
        hull() {
            translate([0, -(len / 2 - r), 0]) cylinder(r = r, h = depth);
            translate([0,  (len / 2 - r), 0]) cylinder(r = r, h = depth);
        }
}

// Flush-recessed underside zip-tie slot pair (bottom stays 100% flat for adhesive)
module ziptie_pair_cutout(cx, cy, span_y, slot_l = 4.8, slot_w = 2.2, ch_depth = 1.8) {
    for (sy = [-span_y / 2, span_y / 2]) {
        translate([cx - slot_l / 2, cy + sy - slot_w / 2, -0.1])
            cube([slot_l, slot_w, floor_t + 0.2]);
    }
    translate([cx - slot_l / 2, cy - span_y / 2 - slot_w / 2, -0.1])
        cube([slot_l, span_y + slot_w, ch_depth + 0.1]);
}

// =============================================================================
// Base Shell
// =============================================================================
module base_shell() {
    pcb_cx = wall + 1.0 + pcb_len / 2;          // USB-C edge sits ~1 mm inside X=wall
    pcb_cy = wall + bay1_y0 + pcb_w / 2;
    bay2_cy = wall + bay1_w + divider_t + bay2_w / 2;

    difference() {
        union() {
            // Sleek beveled outer shell (zero external ears)
            difference() {
                beveled_box(outer_len, outer_w, base_h, corner_r, bev_bottom = true, bev_top = false);
                // Main inner cavity (with rounded inner corners matching outer shell)
                translate([wall, wall, floor_t])
                    linear_extrude(height = inner_h + 1.0)
                        rounded_rect(inner_len, inner_w, max(1.5, corner_r - wall));
            }

            // 4x internal corner M3 screw bosses (integrated cleanly inside the 4 corners)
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

        // Captive M3 hex-nut traps + through-holes (cut cleanly through floor + corner bosses)
        for (pt = boss_pts) {
            translate([pt[0], pt[1], -0.1])
                hex_prism(m3_nut_af, m3_nut_h + 0.1);
            translate([pt[0], pt[1], m3_nut_h + bridge_layer])
                cylinder(d = m3_hole_d, h = base_h);
        }

        // Flush zip-tie mounts in Bay 2 for LINTTL3 (X = 16..71 mm)
        ziptie_pair_cutout(wall + 24.0, bay2_cy, 27.0);
        ziptie_pair_cutout(wall + 52.0, bay2_cy, 27.0);

        // Flush zip-tie mounts in Bay 2 for 5V buck converter (X = 76..102 mm)
        ziptie_pair_cutout(wall + 82.0, bay2_cy, 21.0);
        ziptie_pair_cutout(wall + 96.0, bay2_cy, 21.0);

        // Internal strain-relief zip-tie right behind main cable port
        ziptie_pair_cutout(wall + inner_len - 8.0, bay2_cy, 15.0, slot_l = 4.0, slot_w = 2.0);

        // Clean recessed USB-C stadium cutout on X=0 wall (aligned with T-A7670E)
        if (enable_usbc_cutout) {
            usbc_z = floor_t + standoff_h + 2.6;
            // Inner pass-through slot
            translate([-0.5, pcb_cy, usbc_z])
                stadium_slot_x(10.5, 4.8, wall + 1.0);
            // Outer cosmetic chamfered recess for USB-C plug boot
            translate([-0.1, pcb_cy, usbc_z])
                stadium_slot_x(13.0, 7.2, 1.0);
        }

        // Split-seam circular cable exit port (bottom half in base, top half in lid)
        // Gives a clean round factory look while allowing pre-wired JSTs to drop in!
        translate([outer_len - wall - 0.5, bay2_cy, base_h - main_cable_d / 2 + 1.0])
            rotate([0, 90, 0])
                cylinder(d = main_cable_d, h = wall + 1.0);
        // Open top clearance above semicircle so wires drop straight in
        translate([outer_len - wall - 0.5, bay2_cy - main_cable_d / 2, base_h - main_cable_d / 2 + 1.0])
            cube([wall + 1.0, main_cable_d, main_cable_d]);

        // Split-seam circular coax port for u.FL Wi-Fi & 4G antenna leads
        translate([outer_len - wall - 0.5, pcb_cy, base_h - coax_cable_d / 2 + 0.5])
            rotate([0, 90, 0])
                cylinder(d = coax_cable_d, h = wall + 1.0);
        translate([outer_len - wall - 0.5, pcb_cy - coax_cable_d / 2, base_h - coax_cable_d / 2 + 0.5])
            cube([wall + 1.0, coax_cable_d, coax_cable_d]);

        // Subtle pill-shaped ventilation slots on the Bay 2 outer wall (Y = outer_w)
        if (enable_vents) {
            vent_z = base_h - 6.5;
            for (vx = [28, 40, 52, 64, 76, 88]) {
                translate([wall + vx, outer_w - wall - 0.5, vent_z])
                    stadium_slot_y(7.5, 2.2, wall + 1.0);
            }
        }
    }

    // Internal Bay 1 / Bay 2 divider wall (with clean wire pass-through windows)
    div_y = wall + bay1_w;
    difference() {
        translate([wall + 8.0, div_y, floor_t])
            cube([inner_len - 16.0, divider_t, min(inner_h - 3.0, 9.0)]);
        translate([wall + 24.0, div_y - 0.5, floor_t + 1.5])
            cube([26.0, divider_t + 1.0, 10.0]);
        translate([wall + 74.0, div_y - 0.5, floor_t + 1.5])
            cube([22.0, divider_t + 1.0, 10.0]);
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

    // Low 2.0 mm support rails in Bay 2 so LINTTL3 & buck solder joints stay clear of floor
    for (ry = [-10.0, 10.0]) {
        translate([wall + 14.0, bay2_cy + ry - 1.0, floor_t])
            cube([50.0, 2.0, 2.0]);
    }
    for (ry = [-7.0, 7.0]) {
        translate([wall + 74.0, bay2_cy + ry - 1.0, floor_t])
            cube([28.0, 2.0, 2.0]);
    }
}

// =============================================================================
// Flush Beveled Lid (prints face-down, 100% support-free)
// =============================================================================
module flat_lid() {
    pcb_cy = wall + bay1_y0 + pcb_w / 2;
    bay2_cy = wall + bay1_w + divider_t + bay2_w / 2;
    lip_h = 2.0;
    lip_t = 1.6;

    difference() {
        union() {
            // Matching beveled lid top (printed upside-down so bevel is on build plate)
            beveled_box(outer_len, outer_w, lid_t, corner_r, bev_bottom = true, bev_top = false);

            // Inner alignment lip (notched around the 4 internal corner bosses)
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
                    // Clear internal corner M3 bosses
                    for (pt = boss_pts) {
                        translate([pt[0] - (wall + fit_tol), pt[1] - (wall + fit_tol), -0.1])
                            cylinder(d = boss_d + 1.2, h = lip_h + 0.2);
                    }
                    // Clear the cable & coax exit ports on X=outer_len edge
                    translate([inner_len - 2 * fit_tol - lip_t - 0.5, -0.5, -0.1])
                        cube([lip_t + 1.0, inner_w + 1.0, lip_h + 0.2]);
                }
            }
        }

        // M3 clearance holes + neat counterbores for socket-cap screw heads
        for (pt = boss_pts) {
            translate([pt[0], pt[1], -0.1])
                cylinder(d = m3_hole_d, h = lid_t + lip_h + 0.5);
            translate([pt[0], pt[1], -0.1])
                cylinder(d = m3_head_d, h = m3_head_depth + 0.1);
        }

        // Subtle recessed label on outer lid face (0.4 mm deep, crisp & support-free)
        if (enable_lid_label) {
            translate([outer_len / 2, outer_w / 2, -0.05])
                mirror([1, 0, 0])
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
