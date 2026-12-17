// =====================================================================
//  Bafang M400 CAN-Gateway – Gehäuse (Unterschale + Deckel)
//  PETG/ASA, 0,4-mm-Düse, 0,2 mm Schicht, 4 Wände, 25 % Gyroid
//  Unterschale aufrecht drucken, Deckel liegt schon mit der Außenseite
//  aufs Bett gedreht daneben. Keine Stützen nötig.
//  Stand 12.12.: beide Kabel an einer Stirnseite (Einführung nach unten montieren),
//  CAN 0, CAN 1 und Wandler an der Einführung, ESP mit Antenne am freien Ende,
//  Dichtnut für 1,5-mm-Silikonschnur, Deckel greift außen über, Schrauben M3 oder M4.
// =====================================================================

/* [Platine] */
board        = "custom";        // [devkitc, supermini, custom]
custom_board = [60, 26];        // Board 12.12.: 60 x 26 mm, zwei USB-Buchsen an einer Stirnseite
pcb_standoff = 2;               // Abstand Platine – Boden = Dicke Schaumklebeband (ESP hat keine Löcher)
esp_posts    = false;           // Stützzylinder unter dem ESP (nur für Boards mit Bohrungen nötig)
esp_h        = 12;              // höchstes Teil über der Platinen-Oberseite (Stifte auf der Chip-Seite)
esp_ant_over = 5;               // Funkmodul mit Antenne steht so weit über das Platinenende (in custom_board-Länge enthalten)
esp_ant_w    = 18;              // Breite des Funkmoduls (ESP32-C6-WROOM-1: 18 mm) – nachmessen!
esp_mod_h    = 3.2;             // Dicke des Funkmoduls
pin_end_gap  = 1;               // Stiftleisten enden so weit vor dem Platinenende

/* [Module] – Maße laut AliExpress-Angebot, nach Lieferung nachmessen! */
// CAN-Modul WCMCU-230 (SN65HVD230): 16,1 x 14,5 mm laut Maßbild, 6 Lötpunkte in einer Reihe an der 16-mm-Kante
// stehend: Lötpunkte oben, Drähte flach an der Platine anlöten (über dem Modul nur ca. 2,5 mm bis zum Deckel)
tr_len  = 14.8;                 // CAN-Modul schmale Seite 14,5 + Zugabe (liegend: entlang des Gehäuses, stehend: Höhe)
can_upright = false;            // true: beide CAN-Module stehen hochkant in Schlitzen (Gehäuse ca. 14 mm kürzer)
can_t   = 4.5;                  // Dicke CAN-Modul stehend: Platine + Chip + Lötstellen (nachmessen!)
slot_h  = 5;                    // Höhe der Führungsschlitze für stehende Module
dc_first = false;               // true: Wandler direkt an der Kabeleinführung, CAN-Module dahinter (vor dem ESP)
can_side = true;                // true: CAN-Module stehen längs mit der Rückseite an der linken und rechten Wand,
                                //       der Wandler liegt um 90° gedreht dazwischen (kürzeste Anordnung)
dc_stand = true;                // true (nur mit can_side): Wandler steht hochkant quer hinter den CAN-Modulen,
                                //       Bauteile zeigen nach vorn in die Lücke zwischen den Modulen (braucht H >= 27)
dc_back = 2.6;                  // stehender Wandler: Platine + Lötstellen auf der Rückseite
dc_comp_w = 18;                 // stehender Wandler: Breite des Bereichs mit hohen Bauteilen (Spule, Kondensatoren) – nachmessen!
side_t  = 5.0;                  // Platz je Seitenmodul ab Wand: Platine + Chip + Lötstellen + dünnes Klebeband
tr_wid  = 16.5;                 // CAN-Modul lange Seite 16,1 + Zugabe, quer im Gehäuse
// DC-DC HW-788 7–100 V auf 5 V: 25,8 x 16,5 mm, liegt quer
dc_len  = 17;                 // DC-DC entlang
dc_wid  = 26;                 // DC-DC quer
dc_h    = 7;

/* [Gehäuse] */
W          = 36.6;              // Außenbreite (innen 30,2; CAN-Modul mit Zugabe 29 mm)
H          = 23.6;              // Außenhöhe inkl. Deckel (innen 19,4: ESP mit 12-mm-Stiften, Wandler hochkant 17 mm)
wall       = 3.2;               // dicker wegen Dichtnut 1,6 mm: je 0,8 mm Wand links und rechts der Nut
floor_t    = 1.2;
lid_t_min  = 2.0;               // Deckelstärke ohne Senkung (mit Senkung automatisch dicker, siehe unten)
corner_r   = 3;
gap        = 1;                 // Luft zwischen den Zonen
rib_t      = 0.8;               // Anschlagstege
rib_h      = 3;

/* [Kabel und Zugentlastung] */
cable_d    = 3.2;               // Bafang-Kabel: 3,0 mm gemessen (12.12.) + 0,2 mm, eng für Dichtheit
relief_h   = 9;                 // Höhe des Zugentlastungs-Stegs (Kabel liegt höher, Deckel-Verschlusszunge wird kürzer)
cable_sep  = 6;                 // Mittenabstand der beiden Kabel
relief_w   = 12;                // Zugentlastung für beide Kabel, liegt zwischen den Schraubdomen
relief_l   = 4;
tie_tunnel = [3.2, 1.6];        // Tunnel für 2,5-mm-Kabelbinder (Breite, Höhe)

/* [Deckel, Dichtung, Schrauben] */
groove_w     = 1.6;             // Nut für 1,5-mm-Silikonschnur (oder Dichtmasse)
groove_d     = 1.8;
tongue_w     = 1.0;             // Feder am Deckel drückt die Schnur zusammen
tongue_h     = 0.7;             // Restspalt 1,1 mm → Schnur 1,5 mm wird um ca. 27 % gequetscht
skirt_t      = 1.2;             // Deckelrand, der außen über die Unterschale greift
skirt_c      = 0.25;            // Luft zwischen Deckelrand und Unterschale
skirt_h      = 3;
screw        = "M3";            // [M3, M4]
inserts      = false;           // true: Gewindeeinsätze zum Einschmelzen statt selbstschneidend
screw_len    = 12;              // Schraubenlänge inkl. Senkkopf
screw_sink   = true;            // Senkung für Senkkopfschrauben (ISO 10642 / DIN 7991, 90°)
toggle_on_lid = false;          // Loch für flachen Schalter im Deckel (über dem ESP nur ca. 7 mm Platz!)
toggle_d      = 6.2;

/* [Ansicht] */
view    = "print";             // [print, assembly, parts]
labels  = false;               // Beschriftung der Bauteile (Ansicht von oben)
explode = 0;                   // Deckel in der Zusammenbau-Ansicht anheben

/* [Montage] */
strap_w   = 5.5;                // Kerben für Kabelbinder bis 4,8 mm breit
strap_d   = 1.8;                // Schrägkerbe: Schenkel auf Deckeloberseite bzw. Boden
strap_s   = 1.8;                // Schrägkerbe: Schenkel an der Seitenwand (gleich lang = 45°, druckt ohne Überhang)
strap_x   = [0.28, 0.72];       // Lage der zwei Kabelbinder, Anteil der Länge

$fn = 48;

// ------------------------- abgeleitete Maße -------------------------
bd           = board == "devkitc" ? [52, 25.5] : board == "supermini" ? [22.5, 18] : custom_board;
// [Loch selbstschneidend, Loch Einschmelzmutter, Durchgang, Domdurchmesser, Senkung oben (Kopf max. + 0,2)]
sc           = screw == "M4" ? [3.5, 5.6, 4.5, 9.0, 9.2] : [2.6, 4.0, 3.4, 7.5, 6.9];
sink_d       = sc[4];
sink_depth   = (sink_d - sc[2]) / 2;              // 90°-Kegel bis auf den Durchgang
lid_t        = screw_sink ? max(lid_t_min, ceil((sink_depth + 1.1) * 5) / 5) : lid_t_min;   // >= 1,1 mm Material unter dem Kegel
screw_hole   = inserts ? sc[1] : sc[0];
screw_clear  = sc[2];
boss_d       = inserts ? sc[3] : sc[3] - 1;      // selbstschneidend reicht 1,9 mm Wand (Dom sitzt im Eckblock)
boss_in      = wall + boss_d - 0.5;               // Dome reichen so weit in den Innenraum
relief_ok    = W / 2 - relief_w / 2 - boss_in >= 1.5;   // passt die Zugentlastung zwischen die Dome?
relief_x     = relief_ok ? wall + 1 : boss_in + 0.5;    // sonst (M4) hinter die Dome rücken
end_in       = relief_ok ? max(boss_d + 0.5, relief_l + 2) : relief_x - wall + relief_l + 1;
// Antennenende: Dome unten (bis über das Funkmodul) schmaler, das Modul ragt zwischen die Dome
bc           = boss_d / 2 - 0.5;                  // Dommitte ab Innenwand
pcb_len      = bd[0] - esp_ant_over;              // Platine ohne überstehende Antenne
low_h        = pcb_standoff + 1.6 + esp_mod_h + 0.5;   // bis zu dieser Höhe sind die Dome am Antennenende schmal
low_ext      = (W - 2 * wall - esp_ant_w - 1) / 2;     // so weit dürfen sie dort in den Raum ragen (0,5 mm Luft zum Modul)
r_low        = low_ext - bc;                      // Radius unten
ant_nest     = esp_ant_over > 0 && r_low >= 2;    // geht nicht bei M4 mit Einschmelzmutter (Dom zu dick)
end_out      = ant_nest ? max(pcb_len + low_ext + 0.5, bd[0] + 0.5, pcb_len - pin_end_gap + boss_d) - bd[0] : boss_d;   // Platz hinter der Antennenspitze (Platine, Antenne und Stiftleisten frei von den Domen)
fz     = 0;                               // Unterkante Gehäusekörper (kein Sockel, Boden liegt direkt auf dem Druckbett)
Hb     = H - lid_t - fz;                  // Höhe Unterschale ohne Füße
in_W   = W - 2 * wall;
tx     = can_upright ? can_t : tr_len;     // Platz eines CAN-Moduls entlang des Gehäuses
zone_len = max(dc_wid, tr_wid + 2 * rib_t + 1);  // Zone Wandler + Seitenmodule (nur can_side)
dcs_len = 2 * rib_t + tr_wid + 0.3 + dc_back + 0.2 + rib_t / 2 + gap / 2;   // Zone CAN-Module + stehender Wandler
in_L   = can_side ? end_in + (dc_stand ? dcs_len : zone_len + gap) + bd[0] + end_out
                  : end_in + (can_upright ? 2 * can_t + 3 * rib_t + gap : 2 * tr_len + 2 * gap) + dc_len + gap + bd[0] + end_out;
L      = in_L + 2 * wall;
in_H   = Hb - floor_t;
slot_depth = Hb - floor_t - relief_h;     // Kabelschlitz von der Oberkante
x_can  = dc_first ? wall + end_in + dc_len + gap : wall + end_in;          // Beginn des CAN-Blocks
x_tr0  = can_side ? wall + end_in + (dc_stand ? rib_t : (zone_len - tr_wid) / 2) : x_can + (can_upright ? rib_t : 0);   // CAN 0 Motor
x_tr1  = can_side ? x_tr0 : x_tr0 + tx + (can_upright ? rib_t : gap);                               // CAN 1 Display
can_end = x_tr1 + tx + (can_upright ? rib_t + gap : gap);      // hinter dem CAN-Block
x_dc   = can_side ? (dc_stand ? x_tr0 + tr_wid + rib_t + 0.3 : wall + end_in) : dc_first ? wall + end_in : can_end;                   // Spannungswandler
x_esp  = can_side ? (dc_stand ? x_dc + dc_back + 0.2 + rib_t / 2 + gap / 2 : wall + end_in + zone_len + gap) : dc_first ? can_end : x_dc + dc_len + gap;   // ESP, USB zur Kabelseite, Antenne am freien Ende
assert(abs(x_esp - wall + bd[0] + end_out - in_L) < 0.01, "Längenrechnung inkonsistent");
so     = skirt_c + skirt_t;               // Überstand Deckel

echo(str("Deckel ", lid_t, " mm stark, Senkung ", screw_sink ? str(sink_d, " mm, ", sink_depth, " mm tief") : "keine"));
echo(str("Außenmaß: ", L, " x ", W, " x ", H, " mm (Deckel ", L + 2 * so, " x ", W + 2 * so, "), Innenhöhe ", in_H, " mm, Schrauben ", screw, inserts ? " mit Einsatz" : " selbstschneidend"));
assert(bd[1] <= in_W - 0.6, "Platine zu breit für W");
assert(tr_wid <= in_W - 0.6, "CAN-Modul zu breit für W");
assert(dc_wid <= in_W - 0.6, "DC-DC zu breit für W");
assert(dc_h <= in_H - 1, "DC-DC zu hoch");
assert(pcb_standoff + 1.6 + esp_h + 1 <= in_H, "ESP mit Stiften zu hoch: H vergrößern oder Stifte kürzen");
assert(slot_depth >= cable_d, "Kabelschlitz flacher als Kabel: relief_h verkleinern");
assert(cable_sep - cable_d >= 2, "Kabel zu dicht: Steg zwischen den Schlitzen zu dünn");
assert(wall / 2 - groove_w / 2 >= 0.75, "Wand neben der Dichtnut zu dünn");
assert(boss_in <= wall + end_in, "Schraubdom ragt in ein CAN-Modul");
assert(!(can_upright || can_side) || tr_len + 0.5 <= in_H, "Stehendes CAN-Modul zu hoch");
assert(!can_side || dc_stand || dc_len + 2 * side_t + 2 <= in_W, "Wandler passt nicht zwischen die Seitenmodule");
assert(!dc_stand || can_side, "dc_stand nur zusammen mit can_side");
assert(!dc_stand || dc_len + 0.5 <= in_H, "Stehender Wandler zu hoch: H vergrößern");
assert(!dc_stand || dc_wid <= in_W - 0.6, "Stehender Wandler zu breit");
assert(!dc_stand || dc_comp_w + 1 <= in_W - 2 * side_t, "Bauteile des Wandlers passen nicht zwischen die CAN-Module");
assert(!dc_stand || dc_h - 1.6 + 0.5 <= tr_wid, "Bauteile des Wandlers zu hoch für die Lücke");
assert(!can_side || x_tr0 >= wall + boss_d, "Seitenmodul stößt an die Schraubdome");
assert(!ant_nest || in_H - low_h >= screw_len - lid_t + 0.5, "Dom am Antennenende: zu wenig Gewindelänge über dem Funkmodul");
assert(!ant_nest || bd[0] + end_out - (pcb_len - pin_end_gap) >= boss_d - 0.5 + 0.5, "Stiftleisten reichen bis unter die Dome");

assert(!screw_sink || lid_t - sink_depth >= 1.0, "Deckel unter der Senkung zu dünn");
assert(strap_s <= wall - 0.8, "Kabelbinderkerbe zu tief für die Wand");
assert(strap_s >= strap_d - 0.01, "Schrägkerbe steiler als 45°: Überhang beim Druck");
assert(strap_d <= lid_t - 1.2, "Kabelbinderkerbe zu tief für den Deckel");
assert(L * strap_x[0] - strap_w / 2 > wall + boss_d + 2, "Kabelbinderkerbe zu nah an der Schraube");

// ------------------------------ Helfer ------------------------------
module rbox(l, w, h, r) {
  r2 = max(r, 0.3);
  hull() for (x = [r2, l - r2], y = [r2, w - r2]) translate([x, y, 0]) cylinder(r = r2, h = h);
}
module ring(o_out, o_in, h) {
  difference() {
    translate([o_out, o_out, 0]) rbox(L - 2 * o_out, W - 2 * o_out, h, corner_r - o_out);
    translate([o_in, o_in, -0.1]) rbox(L - 2 * o_in, W - 2 * o_in, h + 0.2, corner_r - o_in);
  }
}
boss_pos = [for (x = [wall + boss_d / 2 - 0.5, L - wall - boss_d / 2 + 0.5],
                 y = [wall + boss_d / 2 - 0.5, W - wall - boss_d / 2 + 0.5]) [x, y]];

// Kabelbinderkerbe an einer Außenkante: Schrägschnitt von Außenkante zu Außenkante (dreieckiges Profil).
// y0 = Außenfläche der Seite, dir = +1 Kerbe geht in +y, -1 in -y; z = 0 ist die Außenfläche (Boden bzw. Deckeloberseite)
module strap_cut(xc, y0, dir) {
  pr = [[-0.1, -0.1], [strap_s, -0.1], [strap_s, 0], [0, strap_d], [-0.1, strap_d]];
  translate([xc - strap_w / 2, y0, 0]) rotate([90, 0, 90]) linear_extrude(strap_w)
    polygon(dir > 0 ? pr : [for (p = pr) [-p[0], p[1]]]);
}
module cable_slot(depth, width) {   // U-Schlitz, Unterkante rund
  hull() {
    translate([0, 0, -depth + width / 2]) rotate([0, 90, 0]) cylinder(d = width, h = wall + 2);
    translate([0, -width / 2, -0.01]) cube([wall + 2, width, 1]);
  }
}

module corner(p, cx, cy, r, z0, h) hull() {     // Dom + Eckblock bis in die Wand
  translate([p[0], p[1], z0]) cylinder(r = r, h = h);
  translate([min(cx, p[0]), min(cy, p[1]), z0]) cube([abs(p[0] - cx), abs(p[1] - cy), h]);
}

// ---------------------------- Unterschale ----------------------------
module base() {
  difference() {
    union() {
      translate([0, 0, fz]) rbox(L, W, Hb, corner_r);
    }
    // Innenraum
    translate([wall, wall, fz + floor_t]) rbox(in_L, in_W, Hb, corner_r - wall);
    // Dichtnut mittig in der Wand
    translate([0, 0, fz + Hb - groove_d])
      ring(wall / 2 - groove_w / 2, wall / 2 + groove_w / 2, groove_d + 0.1);
    // Kabelschlitze Motor und Display, beide auf der linken Stirnseite
    for (dy = [-cable_sep / 2, cable_sep / 2]) translate([-1, W / 2 + dy, fz + Hb]) cable_slot(slot_depth, cable_d);
    // Kabelbinder-Kanäle in den Füßen
    // Kerben für die Kabelbinder an den unteren Außenkanten links und rechts
    for (xf = strap_x) { strap_cut(L * xf, 0, 1); strap_cut(L * xf, W, -1); }
  }
  // Schraubdome, mit beiden Wänden zu einem Eckblock verbunden (keine Spalte in den Ecken)
  for (p = boss_pos) {
    cx = p[0] < L / 2 ? wall - 0.5 : L - wall + 0.5;   // 0,5 mm in die Wand hinein
    cy = p[1] < W / 2 ? wall - 0.5 : W - wall + 0.5;
    far = ant_nest && p[0] > L / 2;                      // Antennenende mit schmalem Domfuß
    zl  = far ? low_h : 0;                               // ab hier voller Dom
    ch  = far ? boss_d / 2 - r_low + 0.01 : 0;           // 45°-Übergang (druckt ohne Stützen)
    translate([0, 0, fz + floor_t - 0.01]) difference() {
      union() {
        if (far) {
          corner(p, cx, cy, r_low, 0, zl);                                        // unten schmal
          hull() { corner(p, cx, cy, r_low, zl - 0.01, 0.01); corner(p, cx, cy, boss_d / 2, zl + ch, in_H + 0.01 - zl - ch); }
        } else corner(p, cx, cy, boss_d / 2, 0, in_H + 0.01);
      }
      translate([p[0], p[1], far ? zl : 1.5]) cylinder(d = screw_hole, h = in_H);
    }
  }
  // Zugentlastung für beide Kabel (liegen oben auf, ein Binder durch den Tunnel um beide)
  translate([relief_x, W / 2 - relief_w / 2, fz + floor_t - 0.01])
      difference() {
        cube([relief_l, relief_w, relief_h]);
        translate([relief_l / 2, -1, relief_h - tie_tunnel[1] - tie_tunnel[0] / 2 - 1.0])   // Tunnel mit 45°-Dach
          rotate([-90, 0, 0]) linear_extrude(relief_w + 2)
            polygon([[-tie_tunnel[0] / 2, 0], [tie_tunnel[0] / 2, 0], [tie_tunnel[0] / 2, -tie_tunnel[1]],
                     [0, -tie_tunnel[1] - tie_tunnel[0] / 2], [-tie_tunnel[0] / 2, -tie_tunnel[1]]]);
      }
  // Platinen-Abstandshalter (aus: ESP wird mit Schaumklebeband aufgeklebt, Stege halten ihn längs)
  if (esp_posts)
  for (dx = [2.5, bd[0] - 2.5], dy = [2.5, bd[1] - 2.5])
    translate([x_esp + dx, W / 2 - bd[1] / 2 + dy, fz + floor_t - 0.01]) cylinder(d = 3.5, h = pcb_standoff);
  // Anschlagstege zwischen den Zonen, Mitte frei für Drähte
  if (can_side)                          // Anschläge vor und hinter den Seitenmodulen
    for (x = [x_tr0 - rib_t, x_tr0 + tr_wid], y = [[wall - 0.5, wall + side_t], [W - wall - side_t, W - wall + 0.5]])
      translate([x, y[0], fz + floor_t - 0.01]) cube([rib_t, y[1] - y[0], slot_h]);
  if (can_upright && !can_side)          // Führungsschlitze für die stehenden CAN-Module
    for (x = [x_tr0 - rib_t, x_tr1 - rib_t, x_tr1 + tx],
         y = [[max(wall - 0.5, W / 2 - tr_wid / 2 - 2), W / 2 - tr_wid / 2 + 3], [W / 2 + tr_wid / 2 - 3, min(W - wall + 0.5, W / 2 + tr_wid / 2 + 2)]])
      translate([x, y[0], fz + floor_t - 0.01]) cube([rib_t, y[1] - y[0], slot_h]);
  for (x = can_side ? [x_esp - gap / 2] : can_upright ? (dc_first ? [x_dc - gap / 2] : [x_esp - gap / 2]) : [x_tr0 - gap / 2, x_tr1 - gap / 2, x_dc - gap / 2, x_esp - gap / 2])   // hinter dem ESP kein Steg mehr
    for (y = [[wall, W / 2 - 3], [W / 2 + 3, W - wall]])
      translate([x - rib_t / 2, y[0], fz + floor_t - 0.01]) cube([rib_t, y[1] - y[0], dc_stand ? slot_h : rib_h]);
}

// ------------------------------- Deckel -------------------------------
// Bereits in Druckrichtung: Außenseite auf z = 0, Innenseite zeigt nach oben.
module lid() {
  difference() {
    union() {
      // Deckelplatte und Rand (greift außen über die Unterschale, Regen läuft außen ab) aus einem Stück,
      // damit keine Naht zwischen Platte und Rand entsteht
      translate([-so, -so, 0]) difference() {
        rbox(L + 2 * so, W + 2 * so, lid_t + skirt_h, corner_r + so);
        translate([skirt_t, skirt_t, lid_t]) rbox(L + 2 * skirt_c, W + 2 * skirt_c, skirt_h + 0.1, corner_r + skirt_c);
      }
      // Feder in die Dichtnut
      translate([0, 0, lid_t - 0.01]) ring(wall / 2 - tongue_w / 2, wall / 2 + tongue_w / 2, tongue_h);
      // Kabelschlitz-Verschluss mit Halbkreis über dem Kabel
      for (dy = [-cable_sep / 2, cable_sep / 2]) translate([0.15, W / 2 + dy - (cable_d - 0.3) / 2, lid_t - 0.01])
        difference() {
          cube([wall - 0.3, cable_d - 0.3, slot_depth - cable_d / 2]);
          translate([-1, (cable_d - 0.3) / 2, slot_depth - cable_d / 2])
            rotate([0, 90, 0]) cylinder(d = cable_d, h = wall + 2);
        }
    }
    // Schraublöcher, Außenseite liegt auf dem Druckbett: Kegel druckt mit 45° ohne Stützen
    // Kerben für die Kabelbinder an den oberen Außenkanten links und rechts (z = 0 ist die Deckeloberseite)
    for (xf = strap_x) { strap_cut(L * xf, -so, 1); strap_cut(L * xf, W + so, -1); }
    for (p = boss_pos) translate([p[0], p[1], -0.1]) {
      cylinder(d = screw_clear, h = lid_t + 1);
      if (screw_sink) cylinder(d1 = sink_d + 0.2, d2 = screw_clear, h = sink_depth + 0.1);
    }
    if (toggle_on_lid) translate([x_esp + bd[0] / 2, W / 2, -0.1]) cylinder(d = toggle_d, h = lid_t + 1);
  }
}

// ------------------- Bauteile (nur zur Ansicht, nicht drucken) -------------------
module parts() {
  zf = fz + floor_t;                                   // Bodenoberkante innen
  // ESP32-C6 DevKit: Platine, Funkmodul (Antennenende Richtung Display), USB-C
  translate([x_esp, W / 2 - bd[1] / 2, zf + pcb_standoff]) {
    color("SeaGreen") cube([pcb_len, bd[1], 1.6]);
    color("Silver") translate([bd[0] - 25.5, bd[1] / 2 - esp_ant_w / 2, 1.6]) cube([25.5, esp_ant_w, esp_mod_h]);
    for (yu = [bd[1] / 2 - 10, bd[1] / 2 + 1])              // zwei USB-C-Buchsen
      color("DimGray") translate([-0.5, yu, 1.6]) cube([7.5, 9, 3.2]);
    for (yh = [0.5, bd[1] - 3])                              // Stiftleisten oben, Höhe esp_h
      color("Gold") translate([9, yh, 1.6]) cube([pcb_len - pin_end_gap - 9, 2.5, esp_h]);
  }
  // CAN 0 (Motor), CAN 1 (Display) und Wandler quer an der Kabelseite
  if (can_side) for (m = [0, 1]) {       // m = 0 linke Wand (CAN 0), m = 1 rechte Wand (CAN 1)
    yp = m == 0 ? wall + 1.0 : W - wall - 1.0 - 1.6;
    yc = m == 0 ? wall + 2.6 : W - wall - 2.6 - 1.75;
    color("RoyalBlue") translate([x_tr0, yp, zf]) cube([tr_wid, 1.6, tr_len]);
    color("Black") translate([x_tr0 + tr_wid / 2 - 2.5, yc, zf + tr_len / 2 - 2.5]) cube([5, 1.75, 5]);
  }
  if (!can_side) for (xt = [x_tr0, x_tr1]) translate([xt, W / 2 - tr_wid / 2, zf])
    if (can_upright) {
      color("RoyalBlue") translate([0.5, 0, 0]) cube([1.6, tr_wid, tr_len]);
      color("Black") translate([2.1, tr_wid / 2 - 2.5, tr_len / 2 - 2.5]) cube([1.75, 5, 5]);
    } else {
      color("RoyalBlue") cube([tr_len, tr_wid, 1.6]);
      color("Black") translate([tr_len / 2 - 2.5, tr_wid / 2 - 2.5, 1.6]) cube([5, 5, 1.5]);
    }
  if (dc_stand) {                         // Platine hochkant quer, Bauteile nach vorn (zur Kabelseite)
    color("DarkSlateBlue") translate([x_dc, W / 2 - dc_wid / 2, zf]) cube([1.6, dc_wid, dc_len]);
    color("Black") translate([x_dc - (dc_h - 1.6), W / 2 - dc_comp_w / 2, zf + 2]) cube([dc_h - 1.6, dc_comp_w, dc_len - 4]);
  }
  dcx = can_side ? dc_wid : dc_len;      // gedreht: lange Seite entlang des Gehäuses
  dcy = can_side ? dc_len : dc_wid;
  if (!dc_stand) translate([x_dc, W / 2 - dcy / 2, zf]) {
    color("DarkSlateBlue") cube([dcx, dcy, 1.6]);
    color("Black") translate([dcx / 2 - 4, dcy / 2 - 4, 1.6]) cube([8, 8, dc_h - 1.6]);
  }
  // Bafang-Kabel durch die Schlitze bis hinter die Zugentlastung
  zc = zf + relief_h + cable_d / 2;
  color("Gainsboro") for (dy = [-cable_sep / 2, cable_sep / 2])
    translate([-15, W / 2 + dy, zc]) rotate([0, 90, 0]) cylinder(d = cable_d - 0.2, h = 15 + wall + end_in);
}

module part_labels() {                // Beschriftung neben dem Gehäuse, mit Hinweislinie
  zt = H + 2;
  // [Text, Textposition, Linie von, Linie bis]
  lab = [["Motorkabel", [-30, W / 2 + 7], [-10, W / 2 + 6], [-10, W / 2 + cable_sep / 2]],
         ["Displaykabel", [-34, W / 2 - 10], [-10, W / 2 - 7], [-10, W / 2 - cable_sep / 2]],
         can_side ? ["CAN 0 (Motor)", [dc_stand ? x_tr0 - 8 : x_tr0 - 4, -13], [x_tr0 + tr_wid / 2, -9], [x_tr0 + tr_wid / 2, wall + 2]]
                  : ["CAN 0 (Motor)", [dc_first ? x_tr0 : x_tr0 - 18, W + 9], [x_tr0 + tx / 2, W + 8], [x_tr0 + tx / 2, W / 2 + 4]],
         can_side ? ["CAN 1 (Display)", [dc_stand ? x_tr0 - 26 : x_tr0 + 2, W + 9], [x_tr0 + tr_wid / 2, W + 8], [x_tr0 + tr_wid / 2, W - wall - 2]]
                  : ["CAN 1 (Display)", [dc_first ? x_tr1 - 24 : x_tr1 - 8, -13], [x_tr1 + tx / 2, -9], [x_tr1 + tx / 2, wall + 4]],
         dc_stand ? ["DC-DC", [x_dc - 3, W + 9], [x_dc + 1, W + 8], [x_dc + 1, W / 2 + 6]] :
         can_side ? ["DC-DC", [x_dc - 20, W + 9], [x_dc + 3, W + 8], [x_dc + 3, W / 2]]
                  : ["DC-DC", [x_dc + 2, W + 9], [x_dc + dc_len / 2, W + 8], [x_dc + dc_len / 2, W / 2 + 4]],
         ["USB", [dc_stand ? x_esp + 10 : dc_first || can_side ? x_esp + 4 : x_esp + 1, -13], [x_esp + 3, -9], [x_esp + 3, W / 2 - 6]],
         ["ESP32-C6 (60 x 26)", [x_esp + 18, W + 9], [x_esp + 30, W + 8], [x_esp + 30, W / 2 + 3]],
         ["Antenne", [L - 24, -13], [L - 14, -9], [L - 14, W / 2 - 6]],
         ["Zugentlastung", [relief_x - 32, -13], [relief_x + 2, -9], [relief_x + 2, W / 2 - 4]]];
  color("Black") for (l = lab) {
    translate([l[1][0], l[1][1], zt]) linear_extrude(0.5) text(l[0], size = 3.2, font = "Liberation Sans:style=Bold");
    hull() { translate([l[2][0], l[2][1], zt]) cylinder(d = 0.5, h = 0.5); translate([l[3][0], l[3][1], zt]) cylinder(d = 0.5, h = 0.5); }
    translate([l[3][0], l[3][1], zt]) cylinder(d = 1.6, h = 0.5);
  }
}

// ------------------------------ Ausgabe ------------------------------
if (view == "print") {                 // Druckbett: Unterschale + Deckel nebeneinander
  base();
  translate([so, W + 8 + so, 0]) lid();
} else if (view == "parts") {          // Unterschale mit allen Bauteilen, ohne Deckel
  color("LightGray") base();
  parts();
  if (labels) part_labels();
} else {                               // Zusammenbau, Deckel angehoben (explode mm)
  color("DimGray") base();
  color("SteelBlue", 0.85) translate([0, W, fz + Hb + lid_t + explode]) rotate([180, 0, 0]) lid();
}
