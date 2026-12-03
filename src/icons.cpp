#include "icons.h"
#include "app.h"

// Em cada desenho (16x16), "INK" vira a cor de texto do tema.
static const QHash<QString, QByteArray> &bodies() {
    static const QHash<QString, QByteArray> h = {
#define S "fill='none' stroke='INK' stroke-linecap='round' stroke-linejoin='round' "
#define S1 "fill='none' stroke='INK' stroke-linejoin='round' "
#define S2 "fill='none' stroke='INK' "
#define BL "fill='none' stroke='#2f86dd' stroke-linecap='round' stroke-linejoin='round' "
    // Arquivo
    {"new", "<path d='M3.5 1.5h6l3 3v10h-9z' fill='#fff' stroke='#6b7785'/><path d='M9.5 1.5v3h3' fill='#d6e6f5' stroke='#6b7785'/>"},
    {"open", "<path d='M1.5 13.5v-10h4l1.5 2h6v2' fill='#f3c14b' stroke='#b98612'/><path d='M1.5 13.5l2.5-6h11l-2.5 6z' fill='#ffdc7d' stroke='#b98612'/>"},
    {"save", "<path d='M1.5 1.5h11l2 2v11h-13z' fill='#3f8fdc' stroke='#1e5f9f'/><rect x='4' y='1.8' width='7' height='4.2' fill='#e8f2fb'/><rect x='8.2' y='2.5' width='1.6' height='2.8' fill='#1e5f9f'/><rect x='3.5' y='8.5' width='9' height='6' fill='#fff'/><path d='M5 10.5h6M5 12.5h6' stroke='#9ab' />"},
    {"saveas", "<path d='M1.5 1.5h11l2 2v11h-13z' fill='#3f8fdc' stroke='#1e5f9f'/><rect x='4' y='1.8' width='7' height='4.2' fill='#e8f2fb'/><rect x='3.5' y='8.5' width='9' height='6' fill='#fff'/><path d='M7 13.5l.7-2.2 5.5-5.5 1.5 1.5-5.5 5.5z' fill='#f6b73c' stroke='#8a5a00' stroke-width='.7'/>"},
    {"macro-rec", "<circle cx='8' cy='8' r='5.5' fill='#e03131' stroke='#a61e1e'/><circle cx='6.5' cy='6.5' r='1.6' fill='#ff8787'/>"},
    {"macro", "<rect x='1.5' y='2.5' width='13' height='11' rx='1.5' fill='#fff' stroke='#6b7785'/><path d='M6 5.2v5.6l4.6-2.8z' fill='#37b24d' stroke='#2b8a3e' stroke-width='.7'/>"},
    {"print", "<rect x='4' y='1.5' width='8' height='5' fill='#fff' stroke='#6b7785'/><rect x='1.5' y='5.5' width='13' height='6' rx='1' fill='#a9b4c0' stroke='#5a6673'/><rect x='4' y='9.5' width='8' height='5' fill='#fff' stroke='#6b7785'/><circle cx='12.6' cy='7.4' r='.8' fill='#37b24d'/>"},
    {"close", "<path d='M4 4l8 8M12 4l-8 8' " S "stroke-width='1.6'/>"},
    {"exit", "<path d='M9.5 2.5h-7v11h7' " S "/><path d='M6.5 8h8m-3-3l3 3-3 3' " BL "stroke-width='1.4'/>"},
    {"recent", "<circle cx='8' cy='8' r='6.2' fill='#fff' stroke='#2f86dd' stroke-width='1.2'/><path d='M8 4.5V8l2.5 1.6' fill='none' stroke='#333' stroke-width='1.2' stroke-linecap='round'/>"},
    // Editar
    {"cut", "<path d='M4.5 1.5l5.2 8.7M11.5 1.5L6.3 10.2' " S "stroke-width='1.3'/><circle cx='4.6' cy='12' r='2.1' " BL "stroke-width='1.4'/><circle cx='11.4' cy='12' r='2.1' " BL "stroke-width='1.4'/>"},
    {"copy", "<rect x='2.5' y='1.5' width='8' height='10' fill='#fff' stroke='#6b7785'/><rect x='5.5' y='4.5' width='8' height='10' fill='#e8f2fb' stroke='#2f86dd'/><path d='M7.5 7.5h4M7.5 9.5h4M7.5 11.5h4' stroke='#8ab'/>"},
    {"paste", "<rect x='2.5' y='2.5' width='10' height='12' rx='1' fill='#c99a5b' stroke='#85602c'/><rect x='5' y='1.2' width='5' height='2.8' rx='.8' fill='#dde3ea' stroke='#5a6673' stroke-width='.8'/><rect x='6.5' y='6.5' width='7' height='8' fill='#fff' stroke='#6b7785'/><path d='M8 9h4M8 11h4M8 13h2' stroke='#8ab'/>"},
    {"crop", "<path d='M4.5 1v10.5H15M1 4.5h10.5V15' " S "stroke-width='1.6'/><path d='M6 10l4-4' stroke='#2f86dd' stroke-dasharray='1.5 1'/>"},
    {"deselect", "<rect x='2' y='2' width='10' height='10' " S1 "stroke-dasharray='2 1.6'/><path d='M9.5 9.5l5 5M14.5 9.5l-5 5' fill='none' stroke='#e03131' stroke-width='1.8' stroke-linecap='round'/>"},
    {"selectall", "<rect x='2' y='2' width='12' height='12' fill='#2f86dd' fill-opacity='.25' stroke='INK' stroke-dasharray='2 1.6'/>"},
    {"invertsel", "<rect x='1.5' y='1.5' width='13' height='13' fill='#2f86dd' fill-opacity='.3' stroke='INK' stroke-dasharray='2 1.6'/><rect x='5' y='5' width='6' height='6' fill='#fff' stroke='INK' stroke-dasharray='1.5 1.2'/>"},
    {"erase-sel", "<rect x='2' y='2' width='10' height='10' " S "stroke-dasharray='2 1.6'/><path d='M7 12l4-4 4 4-2.5 2.5h-3z' fill='#f49ac0' stroke='#a64b78'/>"},
    {"fill-sel", "<rect x='2' y='2' width='12' height='12' fill='#2f86dd' stroke='INK' stroke-dasharray='2 1.6'/>"},
    {"undo", "<path d='M3 6.5h6.5a4 4 0 0 1 0 8H7' " BL "stroke-width='1.8'/><path d='M6.2 2.8L2.5 6.5l3.7 3.7' " BL "stroke-width='1.8'/>"},
    {"redo", "<path d='M13 6.5H6.5a4 4 0 0 0 0 8H9' " BL "stroke-width='1.8'/><path d='M9.8 2.8l3.7 3.7-3.7 3.7' " BL "stroke-width='1.8'/>"},
    {"rewind", "<path d='M7.5 3v10L2 8zM14 3v10L8.5 8z' fill='#2f86dd'/>"},
    {"forward", "<path d='M8.5 3v10L14 8zM2 3v10l5.5-5z' fill='#2f86dd'/>"},
    // Exibir
    {"grid", "<rect x='1.5' y='1.5' width='13' height='13' fill='#fff' stroke='#6b7785'/><path d='M1.5 5.8h13M1.5 10.2h13M5.8 1.5v13M10.2 1.5v13' stroke='#2f86dd' stroke-width='.9'/>"},
    {"ruler", "<path d='M1.5 1.5h13v5h-8v8h-5z' fill='#ffe08a' stroke='#a87b12'/><path d='M5.5 1.5v2M8.5 1.5v3M11.5 1.5v2M1.5 8.5h3M1.5 11.5h2' stroke='#6d4f06'/>"},
    {"zoomin", "<circle cx='6.5' cy='6.5' r='4.7' fill='#e8f4ff' stroke='#4b6f92' stroke-width='1.3'/><path d='M10 10l4.5 4.5' stroke='#8a5a2b' stroke-width='2.2' stroke-linecap='round'/><path d='M4.3 6.5h4.4M6.5 4.3v4.4' stroke='#2f86dd' stroke-width='1.4'/>"},
    {"zoomout", "<circle cx='6.5' cy='6.5' r='4.7' fill='#e8f4ff' stroke='#4b6f92' stroke-width='1.3'/><path d='M10 10l4.5 4.5' stroke='#8a5a2b' stroke-width='2.2' stroke-linecap='round'/><path d='M4.3 6.5h4.4' stroke='#2f86dd' stroke-width='1.4'/>"},
    {"fit", "<rect x='1.5' y='2.5' width='13' height='11' " S "/><path d='M4 7V5h2.5M12 7V5H9.5M4 9v2h2.5M12 9v2H9.5' " BL "stroke-width='1.3'/>"},
    {"actual", "<rect x='1.5' y='2.5' width='13' height='11' " S "/><path d='M4 6l1.3-.8v5.6M10.5 6l1.3-.8v5.6' " BL "stroke-width='1.2'/><circle cx='8.2' cy='6.7' r='.7' fill='#2f86dd'/><circle cx='8.2' cy='9.6' r='.7' fill='#2f86dd'/>"},
    // Imagem
    {"resize", "<rect x='1.5' y='1.5' width='13' height='13' fill='#cfe6fb' stroke='#2f86dd'/><rect x='1.5' y='8.5' width='6' height='6' fill='#fff' stroke='#6b7785'/><path d='M8.5 7.5L12.5 3.5M9.8 3.5h2.7v2.7' " S "/>"},
    {"canvassize", "<rect x='1.5' y='1.5' width='13' height='13' fill='none' stroke='INK' stroke-dasharray='2 1.6'/><rect x='4.5' y='4.5' width='7' height='7' fill='#cfe6fb' stroke='#2f86dd'/>"},
    {"fliph", "<path d='M8 1v14' stroke='INK' stroke-dasharray='2 1.5'/><path d='M6 4v8H1z' fill='#2f86dd'/><path d='M10 4v8h5z' fill='#b8d8f5' stroke='#2f86dd' stroke-width='.8'/>"},
    {"flipv", "<path d='M1 8h14' stroke='INK' stroke-dasharray='2 1.5'/><path d='M4 6h8V1z' fill='#2f86dd'/><path d='M4 10h8v5z' fill='#b8d8f5' stroke='#2f86dd' stroke-width='.8'/>"},
    {"rot-cw", "<path d='M3 10.5A5.2 5.2 0 1 1 8 13.7' " BL "stroke-width='1.7'/><path d='M1 8.2l2 2.8 2.7-2' " BL "stroke-width='1.5' transform='matrix(-1 0 0 1 16 0)'/><rect x='6' y='6.5' width='4' height='4' fill='#b8d8f5'/>"},
    {"rot-ccw", "<g transform='matrix(-1 0 0 1 16 0)'><path d='M3 10.5A5.2 5.2 0 1 1 8 13.7' " BL "stroke-width='1.7'/><path d='M1 8.2l2 2.8 2.7-2' " BL "stroke-width='1.5' transform='matrix(-1 0 0 1 16 0)'/><rect x='6' y='6.5' width='4' height='4' fill='#b8d8f5'/></g>"},
    {"rot-180", "<path d='M2.5 8a5.5 5.5 0 0 1 11 0' " BL "stroke-width='1.7'/><path d='M11 6.5l2.5 2.5L15.5 6' " BL "stroke-width='1.5'/><rect x='5.5' y='9.5' width='5' height='4' fill='#b8d8f5' stroke='#2f86dd' stroke-width='.8'/>"},
    {"flatten", "<path d='M8 1.5l6.5 3L8 7.5l-6.5-3z' fill='#b8d8f5' stroke='#2f86dd'/><path d='M8 8v3.5m-1.8-1.6L8 11.7l1.8-1.8' " S "/><path d='M2 14.3h12' stroke='#2f86dd' stroke-width='2'/>"},
    // Camadas
    {"layer", "<path d='M8 2.5l6.5 3.3L8 9 1.5 5.8z' fill='#b8d8f5' stroke='#2f86dd'/><path d='M1.5 9.5L8 12.8l6.5-3.3' " BL "/>"},
    {"layer-add", "<path d='M7 2l6 3-6 3-6-3z' fill='#b8d8f5' stroke='#2f86dd'/><path d='M1 8.5l6 3' " BL "/><path d='M11.5 8.5v6M8.5 11.5h6' stroke='#2b9a3f' stroke-width='2.2' stroke-linecap='round'/>"},
    {"layer-del", "<path d='M7 2l6 3-6 3-6-3z' fill='#b8d8f5' stroke='#2f86dd'/><path d='M1 8.5l6 3' " BL "/><path d='M9.5 9.5l4.5 4.5M14 9.5L9.5 14' stroke='#e03131' stroke-width='2' stroke-linecap='round'/>"},
    {"layer-dup", "<path d='M6.5 1.5l5 2.5-5 2.5-5-2.5z' fill='#fff' stroke='#6b7785'/><path d='M9.5 7.5l5 2.5-5 2.5-5-2.5z' fill='#b8d8f5' stroke='#2f86dd'/>"},
    {"layer-merge", "<path d='M8 1.5l5 2.5-5 2.5-5-2.5z' fill='#b8d8f5' stroke='#2f86dd'/><path d='M8 7v5m-2.2-2L8 12.2l2.2-2.2' " S "stroke-width='1.3'/><path d='M3 14.3h10' stroke='#2f86dd' stroke-width='1.6'/>"},
    {"layer-up", "<path d='M8 14V3M3.5 7.2L8 2.7l4.5 4.5' " BL "stroke-width='2'/>"},
    {"layer-down", "<path d='M8 2v11M3.5 8.8L8 13.3l4.5-4.5' " BL "stroke-width='2'/>"},
    {"layer-props", "<rect x='1.5' y='2.5' width='13' height='11' rx='1' fill='#fff' stroke='#6b7785'/><path d='M1.5 5.5h13' stroke='#2f86dd' stroke-width='2'/><path d='M4 8.5h1M7 8.5h5.5M4 11h1M7 11h5.5' stroke='#456'/>"},
    {"layer-import", "<path d='M8 6l6 3-6 3.5L2 9z' fill='#b8d8f5' stroke='#2f86dd'/><path d='M8 1v5.5m-2-2l2 2 2-2' " S "stroke-width='1.3'/>"},
    {"rotozoom", "<rect x='4.5' y='4.5' width='7' height='7' fill='#b8d8f5' stroke='#2f86dd' transform='rotate(25 8 8)'/><path d='M2 6a6.3 6.3 0 0 1 10-3M14 10a6.3 6.3 0 0 1-10 3' " S "/>"},
    // Janelas
    {"win-tools", "<path d='M10.5 1.5a3.6 3.6 0 0 0-3.8 4.8l-5 5 2.5 2.8 5.2-5.2a3.6 3.6 0 0 0 5-4L12 7 9.5 6 9 3.5z' fill='#c3ccd6' stroke='#4d5a68'/>"},
    {"win-history", "<circle cx='8.5' cy='8.5' r='5.8' fill='#fff' stroke='#2f86dd' stroke-width='1.3'/><path d='M8.5 5v3.5l2.3 1.5' fill='none' stroke='#333' stroke-width='1.2' stroke-linecap='round'/><path d='M1 4.5l1.8 2.8 2.8-1.6' " BL "stroke-width='1.3'/>"},
    {"win-layers", "<path d='M8 1.5l6.5 3L8 7.5l-6.5-3z' fill='#b8d8f5' stroke='#2f86dd'/><path d='M1.5 8L8 11l6.5-3M1.5 11L8 14l6.5-3' " BL "/>"},
    {"win-colors", "<path d='M8 8V1.5A6.5 6.5 0 0 1 13.6 11.2z' fill='#f7c325'/><path d='M8 8l5.6 3.2A6.5 6.5 0 0 1 2.4 11.2z' fill='#3aa757'/><path d='M8 8L2.4 11.2A6.5 6.5 0 0 1 8 1.5z' fill='#e0463b'/><circle cx='8' cy='8' r='6.5' fill='none' stroke='#555' stroke-width='.8'/>"},
    {"settings", "<circle cx='8' cy='8' r='4.7' fill='none' stroke='#5f7183' stroke-width='2.6' stroke-dasharray='2.1 1.590'/><circle cx='8' cy='8' r='3.8' fill='#9fb0c0' stroke='#5f7183'/><circle cx='8' cy='8' r='1.5' fill='#fff' stroke='#5f7183' stroke-width='.7'/>"},
    {"help", "<circle cx='8' cy='8' r='6.5' fill='#2f86dd'/><path d='M6 6.2a2 2 0 1 1 3 1.8c-.7.4-1 .8-1 1.5' fill='none' stroke='#fff' stroke-width='1.5' stroke-linecap='round'/><circle cx='8' cy='11.8' r='.9' fill='#fff'/>"},
    {"reset", "<path d='M3.5 6A5 5 0 1 1 3 9.2' " S "stroke-width='1.3'/><path d='M3 2.8V6.2h3.4' " S "stroke-width='1.3'/>"},
    {"swap", "<path d='M4.5 11.5v-3a4 4 0 0 1 4-4h3M9.5 2l2.5 2.5L9.5 7M2.5 9.5l2 2.5 2-2.5' " S "stroke-width='1.2'/>"},
    {"bw", "<rect x='6' y='6' width='8' height='8' fill='#fff' stroke='#555'/><rect x='2' y='2' width='8' height='8' fill='#000' stroke='#888'/>"},
    {"check", "<path d='M2.5 8.5l3.5 4L13.5 3.5' fill='none' stroke='#2b9a3f' stroke-width='2.3' stroke-linecap='round' stroke-linejoin='round'/>"},
    {"palette", "<path d='M8 1.5C4 1.5 1.2 4.2 1.2 8s3 6.5 6 6.5c1.5 0 1.6-1.2 1.1-2-.6-1 0-2 1.2-2h2.3c1.7 0 3-1.2 3-3 0-3.5-3-6-6.8-6z' fill='#e9cfa4' stroke='#8a6433'/><circle cx='4.6' cy='7' r='1.1' fill='#e03131'/><circle cx='7' cy='4.4' r='1.1' fill='#f7c325'/><circle cx='10.3' cy='4.7' r='1.1' fill='#2f9e44'/><circle cx='5' cy='10.3' r='1.1' fill='#1c7ed6'/>"},
    {"plus", "<path d='M8 3v10M3 8h10' " S "stroke-width='1.6'/>"},
    {"minus", "<path d='M3 8h10' " S "stroke-width='1.6'/>"},
    {"size", "<rect x='1.5' y='3.5' width='13' height='9' " S "/><path d='M4 8h8M5.5 6.5L4 8l1.5 1.5M10.5 6.5L12 8l-1.5 1.5' " BL "/>"},
    {"position", "<path d='M8 1v14M1 8h14' " S "/><circle cx='8' cy='8' r='2.5' " BL "/>"},
    // Ferramentas
    {"tool-rectselect", "<rect x='1.5' y='3' width='13' height='10' " S1 "stroke-width='1.2' stroke-dasharray='2.2 1.9' stroke-linecap='butt'/>"},
    {"tool-lasso", "<path d='M5 11.5C1 10 .8 5 5 3s9.5-.5 9.5 3.5-4.5 6-8 5.3' " S1 "stroke-width='1.2' stroke-dasharray='2.2 1.7' stroke-linecap='butt'/><circle cx='5.8' cy='11.8' r='1.5' " BL "/><path d='M5.5 13.3c.3 1.2-.5 1.7-1.5 1.9' " BL "/>"},
    {"tool-ellipse", "<ellipse cx='8' cy='8' rx='6.6' ry='5' " S1 "stroke-width='1.2' stroke-dasharray='2.2 1.9' stroke-linecap='butt'/>"},
    {"tool-wand", "<path d='M2 14L9.5 6.5' stroke='#7a4b21' stroke-width='2.4' stroke-linecap='round'/><path d='M8.3 7.7l1.7-1.7' stroke='#f4e3c3' stroke-width='2.4' stroke-linecap='round'/><path d='M12 1v3M12 7v2.5M8.3 4.3h2M13.7 4.3h2M9.3 1.8l1.2 1.2M14.8 1.8l-1.2 1.2M14.8 7l-1.2-1.2' stroke='#e8a917' stroke-width='1.2' stroke-linecap='round'/>"},
    {"tool-movepixels", "<path d='M2 1.5v10l2.7-2.4 1.8 4 1.8-.8-1.8-3.9h3.5z' fill='#2f86dd' stroke='#174d85' stroke-width='.8'/><path d='M12 9.5v5M9.5 12h5M12 9l-1 1.2h2zM12 15l-1-1.2h2zM9 12l1.2-1v2zM15 12l-1.2-1v2z' " S "stroke-width='.7'/>"},
    {"tool-movesel", "<path d='M2 1.5v10l2.7-2.4 1.8 4 1.8-.8-1.8-3.9h3.5z' fill='#fff' stroke='#444' stroke-width='.9'/><path d='M12 9.5v5M9.5 12h5M12 9l-1 1.2h2zM12 15l-1-1.2h2zM9 12l1.2-1v2zM15 12l-1.2-1v2z' " S "stroke-width='.7'/>"},
    {"tool-zoom", "<circle cx='6.5' cy='6.5' r='4.7' fill='#e8f4ff' stroke='#4b6f92' stroke-width='1.3'/><path d='M4 5.5a2.8 2.8 0 0 1 2-1.8' stroke='#fff' stroke-width='1.2' fill='none'/><path d='M10 10l4.5 4.5' stroke='#8a5a2b' stroke-width='2.4' stroke-linecap='round'/>"},
    {"tool-pan", "<path d='M5 14.5c-1-1.5-3-3.7-3.5-5.2-.2-1 .9-1.5 1.7-.7L4.7 10V4.2c0-1.3 1.7-1.3 1.7 0V7.5 2.8c0-1.3 1.7-1.3 1.7 0v4.7-4c0-1.3 1.7-1.3 1.7 0v4.2-2.5c0-1.2 1.7-1.2 1.7 0v5c0 1.8-.7 3-1.2 4.3z' fill='#ffe2c2' stroke='#8a5a2b' stroke-width='.9' stroke-linejoin='round'/>"},
    {"tool-bucket", "<path d='M6.5 2.5l6.5 6-5.5 5.2a1.5 1.5 0 0 1-2 0L1.8 10a1.5 1.5 0 0 1 0-2z' fill='#d8e0e8' stroke='#4d5a68'/><path d='M2.5 8.5h10.2l-5.2 5a1.5 1.5 0 0 1-2 0L1.8 10z' fill='#2f86dd'/><path d='M4.5 5.5c0-5 3.5-5 3.5-1' " S "/><path d='M14 9.5c1.2 1.9 1.6 3.9 0 4-1.6 0-1.2-2.1 0-4z' fill='#2f86dd'/>"},
    {"tool-gradient", "<defs><linearGradient id='g'><stop offset='0' stop-color='#1d5fa8'/><stop offset='1' stop-color='#fff'/></linearGradient></defs><rect x='1.5' y='3.5' width='13' height='9' fill='url(#g)' stroke='#5a6673'/>"},
    {"tool-brush", "<path d='M14.5 1.5c-3 1.5-6 4.5-7.5 7l1.8 1.7c2.5-2 4.8-5.5 5.7-8.7z' fill='#d99a4e' stroke='#7a4b21' stroke-width='.8'/><path d='M6.7 8.8c-2 0-2.5 1.5-2.8 3-.2 1-1 1.5-2.2 1.7 2.5 1.6 6.6 1 7.1-3z' fill='#2f86dd' stroke='#174d85' stroke-width='.8'/>"},
    {"tool-eraser", "<path d='M9.5 2.5l4.5 4.3-6.5 6.7H4.5L2 11z' fill='#f7aecb' stroke='#a64b78'/><path d='M5.7 6.8l4.5 4.2-2.7 2.5H4.5L2 11z' fill='#fff' stroke='#a64b78'/><path d='M7 13.8h7.5' " S "/>"},
    {"tool-pencil", "<path d='M1.8 14.2l1-3.7 8.5-8.5 2.7 2.7-8.5 8.5z' fill='#f7c94b' stroke='#8a5a00' stroke-width='.9' stroke-linejoin='round'/><path d='M1.8 14.2l1-3.7 2.7 2.7z' fill='#f4e3c3' stroke='#8a5a00' stroke-width='.7'/><path d='M1.6 14.4l.6-1.7 1.1 1.1z' fill='#222'/><path d='M9.9 3.4l2.7 2.7' stroke='#8a5a00' stroke-width='.8'/>"},
    {"tool-picker", "<path d='M1.8 14.2l.8-2.7 5.7-5.7 2 2-5.7 5.7z' fill='#cfe6fb' stroke='#4b6f92' stroke-width='.9'/><path d='M7.3 4.3l4.5 4.5 1-1-1-1 2-2c1.8-1.8-.8-4.4-2.6-2.6l-2 2-1-1z' fill='#34414e'/>"},
    {"tool-clone", "<path d='M6.5 8.5c.3-1.5-1.3-2.7-1.3-4.3a2.8 2.8 0 0 1 5.6 0c0 1.6-1.6 2.8-1.3 4.3h3.5c.8 0 1 .5 1 1v2H2v-2c0-.5.2-1 1-1z' fill='#b98a56' stroke='#6d4520' stroke-width='.9'/><path d='M2.5 13.8h11' " BL "stroke-width='1.5'/>"},
    {"tool-recolor", "<path d='M14.5 1.5c-2.5 1-5 3.5-6.3 5.8l1.6 1.5c2.1-1.7 4-4.6 4.7-7.3z' fill='#d99a4e' stroke='#7a4b21' stroke-width='.8'/><path d='M8 7.6c-1.7 0-2.2 1.2-2.4 2.5-.2.9-.9 1.3-1.8 1.4 2.1 1.4 5.5.9 6-2.5z' fill='#e0463b' stroke='#8c1f17' stroke-width='.8'/><path d='M1.2 7.5A5 5 0 0 1 5 2.7M3 1.5l2.3 1L4 4.8M12.5 10.5c-.5 2-2 3.3-4 3.7M10.2 12.3l-2 1.9 2.2 1.2' " BL "/>"},
    {"tool-text", "<path d='M2.5 4.5v-2h11v2M8 2.5v11M5.8 13.5h4.4' " S2 "stroke-width='1.7' stroke-linecap='square' stroke-linejoin='miter'/>"},
    {"tool-line", "<path d='M2 13C3 4 7 4 8 8s5 4 6-5' " BL "stroke-width='1.6'/><circle cx='2' cy='13' r='1.4' fill='#fff' stroke='INK' stroke-width='.8'/><circle cx='14' cy='3' r='1.4' fill='#fff' stroke='INK' stroke-width='.8'/>"},
    {"tool-shapes", "<rect x='1.5' y='1.5' width='8' height='8' fill='#f3c14b' stroke='#a87b12'/><circle cx='10.5' cy='6' r='3.8' fill='#e0463b' fill-opacity='.85' stroke='#8c1f17'/><path d='M7 8l4.5 6.5h-9z' fill='#3f8fdc' fill-opacity='.9' stroke='#1e5f9f' stroke-linejoin='round'/>"},
    // Modos de seleção e formas de desenho
    {"sel-replace", "<rect x='2.5' y='2.5' width='11' height='11' fill='#7db9ee' stroke='#2369ab'/>"},
    {"sel-add", "<path d='M1.5 1.5h8.5v4.5h4.5v8.5H6V10H1.5z' fill='#7db9ee' stroke='#2369ab'/>"},
    {"sel-subtract", "<path d='M1.5 1.5h8.5V6H6v4H1.5z' fill='#7db9ee' stroke='#2369ab'/><rect x='6' y='6' width='8.5' height='8.5' fill='none' stroke='#8a97a5' stroke-dasharray='1.5 1.2'/>"},
    {"sel-intersect", "<rect x='1.5' y='1.5' width='8.5' height='8.5' fill='none' stroke='#8a97a5' stroke-dasharray='1.5 1.2'/><rect x='6' y='6' width='8.5' height='8.5' fill='none' stroke='#8a97a5' stroke-dasharray='1.5 1.2'/><rect x='6' y='6' width='4' height='4' fill='#7db9ee' stroke='#2369ab'/>"},
    {"sel-invert", "<path d='M1.5 1.5H10V6H6v4H1.5zM10 6h4.5v8.5H6V10h4z' fill='#7db9ee' stroke='#2369ab'/>"},
    {"draw-outline", "<rect x='2.5' y='3.5' width='11' height='9' fill='none' stroke='INK' stroke-width='1.8'/>"},
    {"draw-fill", "<rect x='2' y='3' width='12' height='10' fill='#2f86dd'/>"},
    {"draw-both", "<rect x='2.5' y='3.5' width='11' height='9' fill='#7db9ee' stroke='INK' stroke-width='1.8'/>"},
    {"aa-on", "<path d='M2 13.5C2 7 6 2.5 13.5 2.5' " BL "stroke-width='2.4'/>"},
    {"aa-off", "<path d='M1.5 11h3v3h-3zM3.5 8h3v3h-3zM6 5h3v3H6zM9 2.5h5v3H9z' fill='#2f86dd'/>"},
    {"align-left", "<path d='M2 3.5h12M2 6.5h7M2 9.5h12M2 12.5h7' " S "stroke-width='1.2'/>"},
    {"align-center", "<path d='M2 3.5h12M4.5 6.5h7M2 9.5h12M4.5 12.5h7' " S "stroke-width='1.2'/>"},
    {"align-right", "<path d='M2 3.5h12M7 6.5h7M2 9.5h12M7 12.5h7' " S "stroke-width='1.2'/>"},
    {"bold", "<path d='M5 2.5h3.7a2.6 2.6 0 0 1 0 5.2H5zM5 7.7h4.3a2.9 2.9 0 0 1 0 5.8H5z' " S "stroke-width='2'/>"},
    {"italic", "<path d='M7 2.5h5M4 13.5h5M9.5 2.5l-3 11' " S "stroke-width='1.5'/>"},
    {"underline", "<path d='M4.5 2v5.5a3.5 3.5 0 0 0 7 0V2M3.5 14h9' " S "stroke-width='1.5'/>"},
    {"strike", "<path d='M11.5 4.5c-.5-3-7-2.8-7 .2 0 3.8 7.3 2.6 7.3 6.3 0 3.2-7 3.2-7.6 0M2 8h12' " S "stroke-width='1.3'/>"},
    // Ajustes
    {"fx-autolevel", "<path d='M2 14V9M5 14V5M8 14V2M11 14V6M14 14v-4' stroke='#2f86dd' stroke-width='2'/>"},
    {"fx-bw", "<circle cx='8' cy='8' r='6' fill='#fff' stroke='#555'/><path d='M8 2a6 6 0 0 1 0 12z' fill='#222'/>"},
    {"fx-brightness", "<circle cx='8' cy='8' r='3' fill='#f7c325' stroke='#b98612'/><path d='M8 1v2M8 13v2M1 8h2M13 8h2M3 3l1.4 1.4M11.6 11.6L13 13M13 3l-1.4 1.4M4.4 11.6L3 13' stroke='#e0a010' stroke-width='1.3' stroke-linecap='round'/>"},
    {"fx-curves", "<rect x='1.5' y='1.5' width='13' height='13' fill='#fff' stroke='#6b7785'/><path d='M2 14C9 13 7 3 14 2' fill='none' stroke='#e0463b' stroke-width='1.5'/>"},
    {"fx-exposure", "<rect x='1.5' y='1.5' width='13' height='13' fill='#333' stroke='#555'/><path d='M14.5 1.5v13h-13z' fill='#fff'/><path d='M3 5h4M5 3v4' stroke='#fff' stroke-width='1.2'/><path d='M9.5 11.5h4' stroke='#333' stroke-width='1.2'/>"},
    {"fx-highlights", "<circle cx='8' cy='8' r='6' fill='#8a97a5'/><path d='M8 2a6 6 0 0 1 0 12z' fill='#fff8dc'/><circle cx='8' cy='8' r='6' fill='none' stroke='#555'/>"},
    {"fx-hue", "<rect x='1.5' y='3' width='2.6' height='10' fill='#e0463b'/><rect x='4.1' y='3' width='2.6' height='10' fill='#f7c325'/><rect x='6.7' y='3' width='2.6' height='10' fill='#3aa757'/><rect x='9.3' y='3' width='2.6' height='10' fill='#2f86dd'/><rect x='11.9' y='3' width='2.6' height='10' fill='#9c4dcc'/>"},
    {"fx-invert", "<rect x='1.5' y='1.5' width='13' height='13' fill='#fff' stroke='#555'/><path d='M1.5 14.5v-13h13z' fill='#222'/><circle cx='8' cy='8' r='3' fill='#2f86dd'/>"},
    {"fx-invertalpha", "<rect x='1.5' y='1.5' width='13' height='13' fill='#fff' stroke='#555'/><path d='M2 2h3v3H2zM8 2h3v3H8zM5 5h3v3H5zM11 5h3v3h-3zM2 8h3v3H2zM8 8h3v3H8zM5 11h3v3H5zM11 11h3v3h-3z' fill='#bbb'/>"},
    {"fx-levels", "<path d='M1.5 13.5c2 0 2-9 4-9s2 5 3.5 5 1.5-7 3-7 1 11 2.5 11z' fill='#5a6673'/><path d='M1.5 14.5h13' stroke='#2f86dd'/>"},
    {"fx-posterize", "<path d='M1.5 14.5v-3h3.3v-3h3.3v-3h3.3v-3h3.1v12z' fill='#9c4dcc'/>"},
    {"fx-sepia", "<rect x='1.5' y='2.5' width='13' height='11' fill='#e6cfa5' stroke='#85602c'/><circle cx='5' cy='6' r='1.4' fill='#b98a56'/><path d='M2 13l4-4 2.5 2.5L11 8l3.5 5z' fill='#85602c'/>"},
    {"fx-temperature", "<path d='M6.5 9V3a1.5 1.5 0 0 1 3 0v6a3 3 0 1 1-3 0z' fill='#fff' stroke='#555'/><circle cx='8' cy='11.7' r='1.9' fill='#e0463b'/><path d='M8 11V5' stroke='#e0463b' stroke-width='1.4'/>"},
    {"effect", "<path d='M8 1.5l1.6 4.9 4.9 1.6-4.9 1.6L8 14.5l-1.6-4.9L1.5 8l4.9-1.6z' fill='#f7c94b' stroke='#b98612' stroke-width='.8'/>"},
#undef S
#undef S1
#undef S2
#undef BL
    };
    return h;
}

QStringList iconNames() { return bodies().keys(); }
QByteArray iconBody(const QString &n) { return bodies().value(n); }

QByteArray appIconSvg() {
    return R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64">
<defs>
<linearGradient id="bg" gradientUnits="userSpaceOnUse" x1="12" y1="3" x2="52" y2="61"><stop offset="0" stop-color="#5468d4"/><stop offset="1" stop-color="#272c70"/></linearGradient>
<linearGradient id="paint" gradientUnits="userSpaceOnUse" x1="10" y1="0" x2="42" y2="0"><stop offset="0" stop-color="#ffd43f"/><stop offset="0.5" stop-color="#ff7d4d"/><stop offset="1" stop-color="#f23b86"/></linearGradient>
<linearGradient id="hair" gradientUnits="userSpaceOnUse" x1="0" y1="2" x2="0" y2="-13"><stop offset="0" stop-color="#f23b86"/><stop offset="1" stop-color="#b81a68"/></linearGradient>
<linearGradient id="handle" gradientUnits="userSpaceOnUse" x1="-4" y1="0" x2="4" y2="0"><stop offset="0" stop-color="#93eefa"/><stop offset="1" stop-color="#27a3da"/></linearGradient>
<linearGradient id="metal" gradientUnits="userSpaceOnUse" x1="-6" y1="0" x2="6" y2="0"><stop offset="0" stop-color="#ffffff"/><stop offset="1" stop-color="#a9b6d3"/></linearGradient>
</defs>
<rect x="3" y="3" width="58" height="58" rx="14" fill="url(#bg)"/>
<path d="M12.5 38C13.5 23.5 23.5 23 25 35C26.5 50 31 52 36.5 43.5" fill="none" stroke="url(#paint)" stroke-width="9.5" stroke-linecap="round"/>
<g transform="translate(36.2 44) rotate(35)">
<path d="M-3.6-18L-2.5-34.5a2.5 2.5 0 0 1 5 0L3.6-18z" fill="url(#handle)"/>
<path d="M-4.75 0C-4.75-4-6.5-6.5-6-11.5H6C6.5-6.5 4.75-4 4.75 0C3 2.5-3 2.5-4.75 0z" fill="url(#hair)"/>
<path d="M-6-11L-4.6-19.5h9.2L6-11z" fill="url(#metal)"/>
</g>
</svg>)svg";
}

QPixmap iconPixmap(const QString &name, int size, qreal dpr) {
    const bool dark = App::get()->dark;
    const QString key = QString("pd:%1:%2:%3:%4").arg(name).arg(size).arg(dpr).arg(dark);
    QPixmap pm;
    if (QPixmapCache::find(key, &pm)) return pm;
    QByteArray svg;
    if (name == "app") svg = appIconSvg();
    else {
        QByteArray body = bodies().value(name);
        if (body.isEmpty()) body = bodies().value("effect");
        body.replace("INK", dark ? "#e8e8e8" : "#303840");
        svg = "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 16 16'>" + body + "</svg>";
    }
    QBuffer buf(&svg);
    buf.open(QIODevice::ReadOnly);
    QImageReader r(&buf, "svg");
    const int px = qRound(size * dpr);
    r.setScaledSize(QSize(px, px));
    QImage img = r.read();
    if (img.isNull()) { img = QImage(px, px, QImage::Format_ARGB32); img.fill(Qt::transparent); }
    pm = QPixmap::fromImage(img);
    pm.setDevicePixelRatio(dpr);
    QPixmapCache::insert(key, pm);
    return pm;
}

namespace {
class SvgEngine : public QIconEngine {
public:
    explicit SvgEngine(QString n) : name(std::move(n)) {}
    void paint(QPainter *p, const QRect &r, QIcon::Mode m, QIcon::State s) override {
        p->drawPixmap(r, scaledPixmap(r.size(), m, s, p->device()->devicePixelRatioF()));
    }
    QPixmap pixmap(const QSize &sz, QIcon::Mode m, QIcon::State s) override { return scaledPixmap(sz, m, s, 1); }
    QPixmap scaledPixmap(const QSize &sz, QIcon::Mode m, QIcon::State, qreal scale) override {
        const int side = qMin(sz.width(), sz.height());
        QPixmap pm = iconPixmap(name, side, scale);
        if (m != QIcon::Disabled) return pm;
        QImage out(pm.size(), QImage::Format_ARGB32_Premultiplied);
        out.setDevicePixelRatio(scale);
        out.fill(Qt::transparent);
        QPainter p(&out);
        p.setOpacity(0.35);
        QImage g = pm.toImage().convertToFormat(QImage::Format_ARGB32);
        for (int y = 0; y < g.height(); ++y) {
            QRgb *l = reinterpret_cast<QRgb *>(g.scanLine(y));
            for (int x = 0; x < g.width(); ++x) { const int v = qGray(l[x]); l[x] = qRgba(v, v, v, qAlpha(l[x])); }
        }
        p.drawImage(0, 0, g);
        p.end();
        return QPixmap::fromImage(out);
    }
    QIconEngine *clone() const override { return new SvgEngine(name); }
    QString name;
};
} // namespace

QIcon icon(const QString &name) { return QIcon(new SvgEngine(name)); }
