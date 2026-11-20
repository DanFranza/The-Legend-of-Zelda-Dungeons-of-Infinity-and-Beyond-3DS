using UndertaleModLib.Util;
using (var worker = new TextureWorker()) {
    var s = Data.Sprites.ByName("sGemRock");
    worker.ExportAsPNG(s.Textures[0].Texture, "../.build/export/arcade-base.png", null, true);
}
