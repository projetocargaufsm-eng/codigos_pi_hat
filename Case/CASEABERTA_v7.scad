// ============================================================================
// CASE PARAMÉTRICA - RASPBERRY PI + HAT (ESP32 + HX711 + DB15 + POGO 6P)
// RJ45 à esquerda / USBs à direita (+X) + porta magnética rebaixada (-Y)
// ============================================================================

/* [Modo de Visualização / Exportação] */
// "ambos" = mesa de impressão (padrão) | "base" | "tampa" | "montado"
modo = "ambos";

/* [Dimensões Gerais e Tolerâncias] */
parede = 2.4;
parede_fundo = 2.0;
folga_pcb = 1.2;
raio_canto = 3.0;
$fn = 48;

// Dimensões da PCB Raspberry Pi (85.0 x 56.0 mm)
rpi_x = 85.0;
rpi_y = 56.0;
rpi_z = 1.6;
rpi_elev = 4.0;       // Altura dos standoffs inferiores (folga MicroSD)
hat_espacador = 11.5; // Distância entre topo da RPi e base do HAT
hat_z = 1.6;

// Dimensões internas e externas da caixa
box_in_x = rpi_x + 2 * folga_pcb; // 87.4 mm
box_in_y = rpi_y + 2 * folga_pcb; // 58.4 mm
box_out_x = box_in_x + 2 * parede; // 92.2 mm
box_out_y = box_in_y + 2 * parede; // 63.2 mm

// Cotas verticais Z (Z=0 na face inferior externa da base)
z_rpi_bot = parede_fundo + rpi_elev;     // 6.0 mm
z_rpi_top = z_rpi_bot + rpi_z;           // 7.6 mm
z_hat_bot = z_rpi_top + hat_espacador;   // 19.1 mm
z_hat_top = z_hat_bot + hat_z;           // 20.7 mm
z_corte   = z_hat_bot + 0.7;             // 19.8 mm (linha de divisão na PCB do HAT)
tampa_in_h = 18.0;                       // Vão interno acima do corte

/* [Conector DB15 - Parede Esquerda (-X)] */
db15_centro_y = 29.2;     // Centralizado no flange do DB15
db15_largura  = 38.2;     // Largura da janela retangular
db15_altura   = 12.8;     // Altura da janela retangular
db15_offset_z = 6.3;      // Centro vertical acima da face superior do HAT

/* [Conector Pogo Pin Magnético 6P - Parede Frontal (-Y)] */
pogo_centro_x = 21.0;     // Centralizado no conector de 6 pinos
pogo_largura  = 23.6;     // Largura total da abertura
pogo_altura   = 6.6;      // Altura reduzida para encaixe justo
pogo_offset_z = 2.9;      // Rebaixado 3.5 mm em relação à versão anterior

/* [Janelão Retangular do ESP32 - Parede Frontal (-Y)] */
esp32_janela_centro_x = 50.8; // Centro X alinhado ao módulo ESP32
esp32_janela_largura  = 31.2; // Largura total do ESP32 + folga
esp32_janela_z_base   = 0.5;  // Início acima da face superior do HAT
esp32_janela_altura   = 14.8; // Altura total (headers + PCB + USB + shield)

// ============================================================================
// MÓDULOS AUXILIARES
// ============================================================================

module caixa_arredondada(x, y, z, r) {
    hull() {
        for (dx = [r, x - r], dy = [r, y - r]) {
            translate([dx, dy, 0]) cylinder(h = z, r = r);
        }
    }
}

// Rasgo oblongo horizontal na parede frontal (-Y) (Alimentação)
module rasgo_oval_y(largura, altura, profundidade) {
    r = altura / 2;
    hull() {
        translate([-(largura/2 - r), 0, 0])
            rotate([90, 0, 0]) cylinder(h = profundidade, r = r, center = true);
        translate([ (largura/2 - r), 0, 0])
            rotate([90, 0, 0]) cylinder(h = profundidade, r = r, center = true);
    }
}

// Abertura com cantos arredondados na parede frontal (-Y) para o Pogo Pin
module recorte_pogo(largura, altura, profundidade) {
    r = 2.5;
    hull() {
        for (sx = [-(largura/2 - r), (largura/2 - r)],
             sz = [-(altura/2 - r),  (altura/2 - r)]) {
            translate([sx, 0, sz])
                rotate([90, 0, 0]) cylinder(h = profundidade, r = r, center = true);
        }
    }
}

// Janelão retangular na parede frontal (-Y) para o ESP32 inteiro
module recorte_janelao_esp32(espessura) {
    r = 1.0;
    hull() {
        for (sx = [-(esp32_janela_largura/2 - r), (esp32_janela_largura/2 - r)],
             sz = [-(esp32_janela_altura/2 - r),  (esp32_janela_altura/2 - r)]) {
            translate([sx, 0, sz])
                rotate([90, 0, 0]) cylinder(h = espessura * 3, r = r, center = true);
        }
    }
}

// Porta retangular na parede esquerda (-X) para o conector DB15
module recorte_db15_retangular(espessura) {
    r = 0.6;
    hull() {
        for (sy = [-(db15_largura/2 - r), (db15_largura/2 - r)],
             sz = [-(db15_altura/2 - r),  (db15_altura/2 - r)]) {
            translate([0, sy, sz])
                rotate([0, 90, 0]) cylinder(h = espessura * 3, r = r, center = true);
        }
    }
}

// Orelhas externas nos 4 cantos (mantém paredes livres para conectores)
module orelhas_canto(altura) {
    for (cx = [3.6, box_out_x - 3.6], cy = [-2.2, box_out_y + 2.2]) {
        translate([cx, cy, 0])
            cylinder(h = altura, d = 6.8);
    }
}

// ============================================================================
// BASE INFERIOR (RASPBERRY PI)
// ============================================================================

module base() {
    ox = parede;
    oy = parede;
    px = ox + folga_pcb;
    py = oy + folga_pcb;

    difference() {
        union() {
            caixa_arredondada(box_out_x, box_out_y, z_corte, raio_canto);
            orelhas_canto(z_corte);
            // Ressalto macho de encaixe perimetral
            translate([ox - 0.9, oy - 0.9, z_corte])
                difference() {
                    caixa_arredondada(box_in_x + 1.8, box_in_y + 1.8, 1.4, 2.0);
                    translate([0.9, 0.9, -0.1])
                        caixa_arredondada(box_in_x, box_in_y, 1.6, 1.5);
                }
        }

        // Cavidade interna
        translate([ox, oy, parede_fundo])
            caixa_arredondada(box_in_x, box_in_y, z_corte + 2.0, 1.5);

        // --- Parede Esquerda (-X): Slot MicroSD ---
        translate([-1, py + 28.0 - 7.5, z_rpi_bot - 3.2])
            cube([ox + 2.5, 15.0, 3.8]);

        // --- Parede Frontal (-Y): Alimentação, HDMI, Áudio P2 ---
        translate([px + 10.6, oy / 2, z_rpi_top + 1.8])
            rasgo_oval_y(9.8, 4.4, oy * 3);

        translate([px + 32.0 - 8.6, -1, z_rpi_top - 0.2])
            cube([17.2, oy + 2.5, 7.8]);

        translate([px + 53.5, oy + 1, z_rpi_top + 3.0])
            rotate([90, 0, 0]) cylinder(h = oy + 3, d = 7.4);

        // --- Parede Direita (+X): RJ45 à ESQUERDA (Y=10.25) e 2x USB à DIREITA ---
        // Ethernet RJ45 (esquerda na vista +X: centro Y = 10.25 mm)
        translate([ox + box_in_x - 1, py + 10.25 - 8.4, z_rpi_top - 0.2])
            cube([ox + 3, 16.8, 14.2]);

        // USB Stack 1 (meio: centro Y = 29.0 mm)
        translate([ox + box_in_x - 1, py + 29.0 - 7.7, z_rpi_top - 0.2])
            cube([ox + 3, 15.4, 16.5]);

        // USB Stack 2 (direita na vista +X: centro Y = 47.0 mm)
        translate([ox + box_in_x - 1, py + 47.0 - 7.7, z_rpi_top - 0.2])
            cube([ox + 3, 15.4, 16.5]);

        // Furos para insertos térmicos M3 nas 4 orelhas
        for (cx = [3.6, box_out_x - 3.6], cy = [-2.2, box_out_y + 2.2]) {
            translate([cx, cy, z_corte - 6.5])
                cylinder(h = 7.0, d = 4.0);
        }
    }

    // 4 Standoffs M2.5 para Raspberry Pi (58.0 x 49.0 mm)
    for (hx = [3.5, 61.5], hy = [3.5, 52.5]) {
        translate([px + hx, py + hy, parede_fundo - 0.1])
            difference() {
                cylinder(h = rpi_elev + 0.1, d = 6.0);
                cylinder(h = rpi_elev + 0.5, d = 2.2);
            }
    }
}

// ============================================================================
// TAMPA SUPERIOR (HAT + DB15 + POGO PIN REBAIXADO + JANELÃO ESP32)
// ============================================================================

module tampa() {
    ox = parede;
    oy = parede;
    px = ox + folga_pcb;
    py = oy + folga_pcb;
    tampa_total_h = tampa_in_h + parede;

    z_db15_local = (z_hat_top - z_corte) + db15_offset_z;
    z_pogo_local = (z_hat_top - z_corte) + pogo_offset_z;
    z_esp_centro = (z_hat_top - z_corte) + esp32_janela_z_base + (esp32_janela_altura / 2);

    difference() {
        union() {
            caixa_arredondada(box_out_x, box_out_y, tampa_total_h, raio_canto);
            orelhas_canto(tampa_total_h);
        }

        // Cavidade interna
        translate([ox, oy, -0.1])
            caixa_arredondada(box_in_x, box_in_y, tampa_in_h + 0.1, 1.5);

        // Rebaixo fêmea de encaixe perimetral
        translate([ox - 1.05, oy - 1.05, -0.1])
            caixa_arredondada(box_in_x + 2.1, box_in_y + 2.1, 1.6, 2.1);

        // --- Parede Esquerda (-X): Porta Retangular do DB15 ---
        translate([ox / 2, py + db15_centro_y, z_db15_local])
            recorte_db15_retangular(ox);

        // --- Parede Frontal (-Y): Conector Magnético (Rebaixado e Reduzido) ---
        translate([px + pogo_centro_x, oy / 2, z_pogo_local])
            recorte_pogo(pogo_largura, pogo_altura, oy * 3);
        // Chanfro externo leve de guia magnética
        translate([px + pogo_centro_x, 0.25, z_pogo_local])
            recorte_pogo(pogo_largura + 1.2, pogo_altura + 1.2, 1.0);

        // --- Parede Frontal (-Y): Janelão Retangular do ESP32 Inteiro ---
        translate([px + esp32_janela_centro_x, oy / 2, z_esp_centro])
            recorte_janelao_esp32(oy);

        // --- Parede Direita (+X): Topo do RJ45 (esquerda) e USBs (direita) ---
        // Topo Ethernet RJ45 (esquerda: Y = 10.25 mm)
        translate([ox + box_in_x - 1, py + 10.25 - 8.4, -0.1])
            cube([ox + 3, 16.8, (z_rpi_top + 14.0) - z_corte]);

        // Topo USB Stack 1 (meio: Y = 29.0 mm)
        translate([ox + box_in_x - 1, py + 29.0 - 7.7, -0.1])
            cube([ox + 3, 15.4, (z_rpi_top + 16.3) - z_corte]);

        // Topo USB Stack 2 (direita: Y = 47.0 mm)
        translate([ox + box_in_x - 1, py + 47.0 - 7.7, -0.1])
            cube([ox + 3, 15.4, (z_rpi_top + 16.3) - z_corte]);

        // Rasgos de ventilação no teto
        for (vx = [18 : 6 : 68]) {
            translate([px + vx, py + 10.0, tampa_in_h - 0.5])
                cube([2.2, 36.0, parede + 1.0]);
        }

        // Furos passantes + escareado com chanfro 45° para impressão invertida sem suporte
        for (cx = [3.6, box_out_x - 3.6], cy = [-2.2, box_out_y + 2.2]) {
            translate([cx, cy, -0.1])
                cylinder(h = tampa_total_h + 0.2, d = 3.3);
            translate([cx, cy, tampa_total_h - 4.3])
                cylinder(h = 1.35, d1 = 3.3, d2 = 5.8);
            translate([cx, cy, tampa_total_h - 3.0])
                cylinder(h = 3.2, d = 5.8);
        }
    }
}

// ============================================================================
// RENDERIZAÇÃO NA MESA DE IMPRESSÃO (Z = 0)
// ============================================================================

if (modo == "base") {
    base();
} else if (modo == "tampa") {
    translate([0, box_out_y, tampa_in_h + parede]) rotate([180, 0, 0]) tampa();
} else if (modo == "montado") {
    color("SlateGray") base();
    color("SteelBlue", 0.85) translate([0, 0, z_corte]) tampa();
} else {
    // Base à esquerda (fundo em Z=0) e Tampa à direita (teto invertido em Z=0)
    base();
    translate([box_out_x + 12, box_out_y, tampa_in_h + parede])
        rotate([180, 0, 0]) tampa();
}