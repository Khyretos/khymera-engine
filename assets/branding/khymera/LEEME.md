# Khymera Game Engine — Kit App & Web

Archivos de marca listos para producción, sacados del *Manual de Identidad Visual v1.0*.
Todos los logos son vectoriales (SVG) con fondo transparente; los PNG se han exportado a partir de esos SVG.

## 01_Logos
`SVG/` es el formato preferente para web. `PNG/` está en 512, 1024 y 2048 px de ancho.

| Archivo | Uso |
|---|---|
| `khymera_vertical_positivo` | Logo principal, fondos blancos o claros |
| `khymera_vertical_negativo` | Logo principal, fondos oscuros |
| `khymera_vertical_sobre_naranja` | Sobre naranja #F56E0A |
| `khymera_vertical_mono_negro` / `_mono_blanco` | Una tinta |
| `khymera_horizontal_positivo` / `_negativo` | Cabeceras, navbar, firmas, banners |
| `khymera_isotipo_positivo` | Avatares y sellos, con partículas |
| `khymera_isotipo_reducido_*` | Tamaños pequeños, sin partículas |
| `khymera_logotipo_descriptor_*` | KHYMERA + GAME ENGINE, sin símbolo |
| `khymera_logotipo_simple_*` | Solo KHYMERA, para tamaños reducidos |

## 02_App
- **iOS/**: `AppIcon-1024.png` (para Xcode basta con este) y el resto de tamaños clásicos. Son cuadrados y sin transparencia, porque iOS ya redondea las esquinas.
- **Android/**: icono adaptativo con `ic_launcher_foreground` + color de fondo en `values/`, los XML de `mipmap-anydpi-v26/`, los iconos clásicos `ic_launcher` / `ic_launcher_round` en las 5 densidades y `PlayStore-512.png`.
- **_variantes/**: los mismos juegos de iconos con fondo naranja y con fondo blanco. La versión por defecto es la de fondo negro.

## 03_Web
Hay que subir los archivos a la raíz del sitio y pegar `head-snippet.html` dentro del `<head>`.
Incluye favicon (`.ico`, `.svg` y PNG en 16/32/48), `apple-touch-icon`, los iconos PWA (192/512 y maskable), `site.webmanifest`, la imagen para redes `og-image-1200x630` y `khymera-tokens.css` con los colores y la tipografía.

## 04_Splash
`splash-2732x2732.png` es la pantalla de arranque de la app. `pantalla-carga-1920x1080` es la pantalla de carga en formato 16:9.

## Reglas clave del manual
- **Colores**: Negro Quimera `#0A0A0A` · Naranja Ignición `#F56E0A` · Blanco `#FFFFFF`. Neutros: Carbón `#17171A`, Acero `#2A2A30`, Humo `#8A8A93`, Hueso `#F2F0EB`.
- **Tipografía**: Saira Condensed Black Italic para titulares y Saira Regular/Medium/Bold para texto (Google Fonts).
- **Tamaños mínimos (ancho)**: principal 120 px · horizontal 160 px · isotipo 48 px · isotipo reducido 24 px. Por debajo de 120 px se quita GAME ENGINE.
- **Área de respeto**: 2X por cada lado, donde X es la altura de la barra GAME ENGINE.
- **No**: deformar, rotar, cambiar colores, usar con poco contraste, recomponer los elementos ni poner el logo sobre fondos complejos.
