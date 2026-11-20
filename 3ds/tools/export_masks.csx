// UndertaleModCli script: dumps the collision masks of the sprites the port collides with into ../.build/export/masks.json.
// Run from .build:  ./utmt-bin/UndertaleModCli load port/apk/assets/game.droid --scripts ../3ds/tools/export_masks.csx
using System.IO;
using System.Linq;
using System.Text;

var wanted = new[] {
    "sSword0", "sSword1", "sSword2", "sSword3", "sSword4", "sSword5", "sPot", "sLink_HitBox", "sWallMask", "sFrog",
    "sEnemy_Octorok_Up", "sEnemy_Octorok_Down", "sEnemy_Octorok_Left", "sEnemy_Octorok_Right",
    "sEnemy_Keese_Flying", "sEnemy_Rope_Up", "sEnemy_Rope_Down", "sEnemy_Rope_Left", "sEnemy_Rope_Right", "sEnemy_Zol",
    "sEnemy_Rat_Walk_Up", "sEnemy_Rat_Walk_Down", "sEnemy_Rat_Walk_Left", "sEnemy_Rat_Walk_Right",
    "sEnemy_Rat_Stand_Up", "sEnemy_Rat_Stand_Down", "sEnemy_Rat_Stand_Left", "sEnemy_Rat_Stand_Right",
    "sEnemy_Pikit", "sEnemy_Pikit_Shooting", "sEnemy_Cannon", "sEnemy_Medusa", "sEnemy_Beamos", "sEnemy_MovingSpikeBlock",
    "sEnemy_Soldier_Advanced_Up", "sEnemy_Soldier_Advanced_Down", "sEnemy_Soldier_Advanced_Left", "sEnemy_Soldier_Advanced_Right",
    "sEnemy_Soldier_Slasher_Up", "sEnemy_Soldier_Slasher_Down", "sEnemy_Soldier_Slasher_Left", "sEnemy_Soldier_Slasher_Right",
    "sEnemy_Bubble", "sEnemy_SkeletonBody_Standing", "sEnemy_SkeletonBody_Jumping", "sEnemy_Hinox_Walk_Down",
    "sEnemy_Eyegore_Stand", "sEnemy_Eyegore_Walk_Down", "sEnemy_Geldman_Walk", "sEnemy_Geldman_Jump",
    "sEnemy_Goriya_Down", "sEnemy_Goriya_Up", "sEnemy_Goriya_Left", "sEnemy_Goriya_Right", "sEnemy_Goriya_Stand",
    "sEnemy_Zazak_Up", "sEnemy_Zazak_Down", "sEnemy_Zazak_Left", "sEnemy_Zazak_Right",
    "sEnemy_Zirro_Up", "sEnemy_Zirro_Down", "sEnemy_Zirro_Left", "sEnemy_Zirro_Right",
    "sEnemy_Armos", "sEnemy_Leever_Walking", "sEnemy_Leever_Wake", "sEnemy_Leever_Sleep",
    "sEnemy_Wizzrobe_Down", "sEnemy_Wizzrobe2_Down", "sEnemy_Kodongo_Walk_Down", "sEnemy_Kodongo_Shoot_Down", "sEnemy_Helmasaur_Down",
    "sEnemy_SnapDragon_Up", "sEnemy_SnapDragon_Down", "sEnemy_Poe", "sEnemy_FloatingHead",
    "sEnemy_Moldorm_Head", "sEnemy_BuzzBlob", "sEnemy_BuzzBlob_Shock", "sEnemy_Bari_Walking", "sEnemy_Bari_Shock",
    "sEnemy_Gibdo_Up", "sEnemy_Gibdo_Down", "sEnemy_Gibdo_Left", "sEnemy_Gibdo_Right",
    "sEnemy_Buzz_Up", "sEnemy_Buzz_Down", "sEnemy_Buzz_Left", "sEnemy_Buzz_Right",
    "sEnemy_Ropa", "sEnemy_Tektite_Standing", "sEnemy_Tektite_Jumping", "sEnemy_HardhatBeetle",
    "sEnemy_Crab", "sEnemy_Hoarder", "sEnemy_Popo",
    "sEnemy_Soldier_Simple_Up", "sEnemy_Soldier_Simple_Down", "sEnemy_Soldier_Simple_Left", "sEnemy_Soldier_Simple_Right",
    "sBoss_Armos", "sBoss_Aghanim_Down", "sBoss_Aghanim_Up", "sBoss_Aghanim_Left", "sBoss_Aghanim_Right",
    "sBoss_Lanmola_Head", "sBoss_Lanmola_Body", "sBoss_Lanmola_Tail",
    "sBoss_Moldorm_Head", "sBoss_Moldorm_Body_Large", "sBoss_Moldorm_Tail", "sSwordBeam",
};
var sb = new StringBuilder("{\n");
foreach (var name in wanted)
{
    var s = Data.Sprites.ByName(name);
    if (s == null) { Console.WriteLine("MISSING " + name); continue; }
    var masks = s.CollisionMasks.Select(m => m.Data == null ? "" : BitConverter.ToString(m.Data).Replace("-", "").ToLowerInvariant());
    sb.AppendLine($"  \"{name}\": {{\"w\": {s.Width}, \"h\": {s.Height}, \"ox\": {s.OriginX}, \"oy\": {s.OriginY}, " +
        $"\"left\": {s.MarginLeft}, \"top\": {s.MarginTop}, \"right\": {s.MarginRight}, \"bottom\": {s.MarginBottom}, " +
        $"\"bboxmode\": {s.BBoxMode}, \"sepmasks\": \"{s.SepMasks}\", \"frames\": {s.Textures.Count}, " +
        $"\"masks\": [{string.Join(", ", masks.Select(m => "\"" + m + "\""))}]}},");
}
sb.Append("  \"_end\": {}\n}\n");
Directory.CreateDirectory("../.build/export");
File.WriteAllText("../.build/export/masks.json", sb.ToString());
Console.WriteLine("MASKS DONE");
