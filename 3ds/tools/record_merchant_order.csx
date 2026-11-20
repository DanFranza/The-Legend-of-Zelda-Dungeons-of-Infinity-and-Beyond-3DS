// Apply to a copy of GameMaker's data.win or game.droid with UndertaleModCli.
using System.Text.RegularExpressions;
using UndertaleModLib.Compiler;

string InsertAfter(string source, string marker, string insert)
{
    int pos = source.IndexOf(marker, StringComparison.Ordinal);
    if (pos < 0 || source.IndexOf(marker, pos + marker.Length, StringComparison.Ordinal) >= 0)
        throw new InvalidOperationException("Unsupported or already patched game: " + marker);
    return source.Insert(pos + marker.Length, "\n" + insert);
}

const string gameEvent = "gml_Object_oGame_Create_0";
const string shopEvent = "gml_Object_oShop_Create_0";
string game = GetDecompiledText(gameEvent).Replace("\r\n", "\n");
string shop = GetDecompiledText(shopEvent).Replace("\r\n", "\n");
if (game.Contains("DOITraceRounds") || shop.Contains("DOITraceRounds") ||
    !shop.Contains("ds_list_find_value(global.UnusedShopKeepers, 0)") ||
    !shop.Contains("ShopKeeperInst.sprite_index = sShopKeeper_Justin;"))
    throw new InvalidOperationException("Unsupported GameMaker shop creation.");

game = InsertAfter(game, "global.ShopkeeperJustin = false;", """
    global.DOITraceRounds = array_create(14, 0);
    global.DOITraceFile = "merchant-order-" + string(global.UserIndex) + ".txt";
    if (!global.Continue || !file_exists(global.DOITraceFile))
    {
        var _doiFile = file_text_open_write(global.DOITraceFile);
        if (_doiFile >= 0)
        {
            file_text_write_string(_doiFile, "DOI_KEEPERS_V1");
            file_text_writeln(_doiFile);
            file_text_close(_doiFile);
        }
    }
    else
    {
        var _doiFile = file_text_open_read(global.DOITraceFile);
        if (_doiFile >= 0)
        {
            file_text_readln(_doiFile);
            while (!file_text_eof(_doiFile))
            {
                var _doiLine = string_split(file_text_readln(_doiFile), " ", true);
                if (array_length(_doiLine) == 26 && _doiLine[0] == "D")
                {
                    var _doiLevel = real(_doiLine[1]);
                    if (_doiLevel >= 1 && _doiLevel <= 13)
                    {
                        global.DOITraceRounds[_doiLevel] = real(_doiLine[2]);
                    }
                }
            }
            file_text_close(_doiFile);
        }
    }
    """);

shop = InsertAfter(shop, "if (ShopType == UnknownEnum.Value_0)\n{", """
        var _doiLevel = global.Level.Index;
        var _doiDeck = "";
        var _doiRecord = !global.SaveLevel && _doiLevel >= 1 && _doiLevel <= 13 && file_exists(global.DOITraceFile);
        if (_doiRecord && !variable_struct_exists(global.Level, "DOITraceRound"))
        {
            if (ds_list_size(global.UnusedShopKeepers) != 23)
            {
                _doiRecord = false;
            }
            else
            {
                global.DOITraceRounds[_doiLevel] += 1;
                global.Level.DOITraceRound = global.DOITraceRounds[_doiLevel];
                global.Level.DOITracePosition = 0;
                _doiDeck = "D " + string(_doiLevel) + " " + string(global.Level.DOITraceRound);
                for (var _doiI = 0; _doiI < 23; _doiI++)
                {
                    _doiDeck += " " + string(ds_list_find_value(global.UnusedShopKeepers, _doiI));
                }
            }
        }
    """);

shop = InsertAfter(shop, "ShopKeeperInst.ShopInst = id;", """
        if (_doiRecord)
        {
            var _doiSprite = ShopKeeperInst.sprite_index;
            var _doiPortrait = (_doiSprite == sShopKeeper_Mines) ? 23 : ((_doiSprite == sShopKeeper_Justin) ? 24 : real(string_delete(sprite_get_name(_doiSprite), 1, 11)));
            var _doiFile = file_text_open_append(global.DOITraceFile);
            global.Level.DOITracePosition += 1;
            if (_doiFile >= 0)
            {
                if (_doiDeck != "")
                {
                    file_text_write_string(_doiFile, _doiDeck);
                    file_text_writeln(_doiFile);
                }
                file_text_write_string(_doiFile, string(_doiLevel) + " " + string(global.Level.DOITraceRound) + " " + string(global.Level.DOITracePosition) + " " + string(_doiPortrait));
                file_text_writeln(_doiFile);
                file_text_close(_doiFile);
            }
        }
    """);

// The decompiler's synthetic enum names describe literal values, not game assets.
string StripSyntheticEnums(string source)
{
    source = Regex.Replace(source, @"(?m)^enum UnknownEnum\s*\{[^}]*\}", "");
    return Regex.Replace(source, @"\bUnknownEnum\.Value_(\d+)\b", "$1");
}

var patch = new CodeImportGroup(Data) { AutoCreateAssets = false };
patch.QueueReplace(gameEvent, StripSyntheticEnums(game));
patch.QueueReplace(shopEvent, StripSyntheticEnums(shop));
patch.Import();
