// Local, opt-in MCP transport. Included by editor.cpp; runs on the editor thread.
#include <engine/shared/json.h>
#include <engine/shared/jsonwriter.h>
#include <game/editor/mapitems/layer_group.h>
#include <game/editor/mapitems/layer_tiles.h>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace EditorMcp
{
namespace fs = std::filesystem;
static int Int(const json_value *p, const char *key, int lo, int hi)
{
 const auto *v = json_object_get(p, key);
 if(v->type != json_integer || v->u.integer < lo || v->u.integer > hi)
  throw std::runtime_error(std::string("Invalid integer: ") + key);
 return (int)v->u.integer;
}
static void Num(CJsonWriter &w, const char *key, int value) { w.WriteAttribute(key); w.WriteIntValue(value); }
static void Str(CJsonWriter &w, const char *key, const char *value) { w.WriteAttribute(key); w.WriteStrValue(value); }
static void Tick(CEditor *e)
{
 const char *dir = std::getenv("DDNET_MCP_DIR");
 if(!dir || !*dir) return;
 static auto last = std::chrono::steady_clock::now();
 auto now = std::chrono::steady_clock::now();
 if(now - last < std::chrono::milliseconds(40)) return;
 last = now;
 try
 {
  const fs::path root = fs::path(reinterpret_cast<const char8_t *>(dir));
  if(!fs::is_directory(root)) return;
  // Only fully published UUID request files are accepted. One per frame.
  for(const auto &entry : fs::directory_iterator(root))
  {
   const auto name = entry.path().filename().string();
   if(name.size() != 40 || name.substr(32) != ".request") continue;
   if(name.substr(0,32).find_first_not_of("0123456789abcdef") != std::string::npos) continue;
   if(entry.file_size() > 1024 * 1024) { fs::remove(entry.path()); continue; }
   std::ifstream input(entry.path(), std::ios::binary);
   std::string data((std::istreambuf_iterator<char>(input)), {});
   input.close();
   // Claim before executing: a failed response write must not replay edits.
   fs::path claimed=root/(name.substr(0,32)+".processing");
   fs::rename(entry.path(),claimed);
   std::unique_ptr<json_value, decltype(&json_value_free)> request(JsonParse(data.data(), data.size()), json_value_free);
   CJsonStringWriter w;
   w.BeginObject();
   try
   {
    if(!request || request->type != json_object) throw std::runtime_error("Invalid JSON request");
    const auto *p = request.get();
    const auto *deadline=json_object_get(p,"deadline");
    const auto seconds=std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    if(deadline->type != json_integer || deadline->u.integer<seconds) throw std::runtime_error("Request expired");
    const std::string op = json_string_get(json_object_get(p, "op"));
    auto *map = e->Map();
    if(!map) throw std::runtime_error("No open map");
    if(op == "status")
    {
     Str(w, "filename", map->m_aFilename);
     w.WriteAttribute("modified"); w.WriteBoolValue(map->m_Modified);
     w.WriteAttribute("groups"); w.BeginArray();
     for(size_t g = 0; g < map->m_vpGroups.size(); ++g)
     {
      const auto &group = map->m_vpGroups[g];
      w.BeginObject(); Num(w,"group",(int)g); Str(w,"name",group->m_aName);
      w.WriteAttribute("layers"); w.BeginArray();
      for(size_t l = 0; l < group->m_vpLayers.size(); ++l)
      {
       const auto &layer = group->m_vpLayers[l];
       w.BeginObject(); Num(w,"layer",(int)l); Str(w,"name",layer->m_aName); Str(w,"type",layer->TypeName());
       if(layer->m_Type == LAYERTYPE_TILES)
       {
        auto t = std::static_pointer_cast<CLayerTiles>(layer);
        Num(w,"width",t->m_Width); Num(w,"height",t->m_Height); Num(w,"image",t->m_Image);
        w.WriteAttribute("editable"); w.WriteBoolValue(!t->m_Readonly && !t->m_HasTele && !t->m_HasSpeedup && !t->m_HasSwitch && !t->m_HasTune);
       }
       w.EndObject();
      }
      w.EndArray(); w.EndObject();
     }
     w.EndArray();
    }
    else if(op == "new_map")
    {
     e->AddDefaultMap();
     Str(w,"note","Created and selected a new default map tab");
    }
    else if(op == "screenshot")
    {
     const std::string file="screenshots/mcp_"+name.substr(0,32)+".png";
     char full[IO_MAX_PATH_LENGTH];
     e->Storage()->GetCompletePath(IStorage::TYPE_SAVE,file.c_str(),full,sizeof(full));
     e->Graphics()->TakeCustomScreenshot(file.c_str());
     Str(w,"screenshot_path",full);
    }
    else if(op == "undo" || op == "redo")
    {
     w.WriteAttribute("changed"); w.WriteBoolValue(op == "undo" ? map->m_EditorHistory.Undo() : map->m_EditorHistory.Redo());
    }
    else if(op == "save_copy")
    {
     const std::string file = json_string_get(json_object_get(p,"name"));
     if(file.empty() || file.size()>64 || file.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string::npos)
      throw std::runtime_error("Use 1-64 letters, digits, underscore or hyphen for name");
     const std::string path = "maps/mcp_" + file + ".map";
     if(e->Storage()->FileExists(path.c_str(), IStorage::TYPE_SAVE)) throw std::runtime_error("Copy already exists; choose a new name");
     if(!e->Save(path.c_str())) throw std::runtime_error("Save could not be queued");
     Str(w,"queued_copy",path.c_str()); Str(w,"note","Save finishes asynchronously; check editor for errors");
    }
    else if(op == "region" || op == "fill" || op == "paint" || op == "focus")
    {
     int g = Int(p,"group",0,(int)map->m_vpGroups.size()-1);
     auto group = map->m_vpGroups[g];
     int l = Int(p,"layer",0,(int)group->m_vpLayers.size()-1);
     if(group->m_vpLayers[l]->m_Type != LAYERTYPE_TILES) throw std::runtime_error("Select a tile layer");
     auto t = std::static_pointer_cast<CLayerTiles>(group->m_vpLayers[l]);
     if(op == "focus")
     {
      int x=Int(p,"x",0,t->m_Width-1), y=Int(p,"y",0,t->m_Height-1);
      map->m_SelectedGroup=g; map->m_vSelectedLayers={l};
      e->MapView()->SetWorldOffset(vec2(x*32.0f+16,y*32.0f+16));
     }
     else
     {
      EditorTileStateChangeHistory<STileStateChange> changes;
      auto stage = [&](const json_value *tile) {
       int x=Int(tile,"x",0,t->m_Width-1), y=Int(tile,"y",0,t->m_Height-1);
       int index=Int(tile,"index",0,255), flags=Int(tile,"flags",0,11);
       if(flags & ~11) throw std::runtime_error("Invalid tile flags");
       CTile value{}; value.m_Index=(unsigned char)index; value.m_Flags=(unsigned char)flags;
       auto &change=changes[y][x];
       if(!change.m_Changed) change={true,t->GetTile(x,y),value}; else change.m_Current=value;
      };
      if(op == "paint")
      {
       const auto *tiles=json_object_get(p,"tiles");
       if(tiles->type != json_array || tiles->u.array.length==0 || tiles->u.array.length>65536) throw std::runtime_error("Expected 1-65536 tiles");
       for(unsigned i=0;i<tiles->u.array.length;i++) stage(tiles->u.array.values[i]);
      }
      else
      {
       int x=Int(p,"x",0,t->m_Width-1),y=Int(p,"y",0,t->m_Height-1);
       int width=Int(p,"width",1,256),height=Int(p,"height",1,256);
       if(width>t->m_Width-x || height>t->m_Height-y) throw std::runtime_error("Region exceeds layer bounds");
       if(op == "region")
       {
        Num(w,"x",x); Num(w,"y",y); Num(w,"width",width); Num(w,"height",height);
        w.WriteAttribute("rows"); w.BeginArray();
        for(int yy=y;yy<y+height;yy++) { w.BeginArray(); for(int xx=x;xx<x+width;xx++) { auto tile=t->GetTile(xx,yy); w.BeginArray(); w.WriteIntValue(tile.m_Index); w.WriteIntValue(tile.m_Flags); w.EndArray(); } w.EndArray(); }
        w.EndArray();
       }
       else
       {
        CTile value{}; value.m_Index=(unsigned char)Int(p,"index",0,255); int flags=Int(p,"flags",0,11);
        if(flags & ~11) throw std::runtime_error("Invalid flags");
        value.m_Flags=(unsigned char)flags;
        for(int yy=y;yy<y+height;yy++) for(int xx=x;xx<x+width;xx++) changes[yy][xx]={true,t->GetTile(xx,yy),value};
       }
      }
      if(op != "region")
      {
       if(t->m_Readonly || t->m_HasTele || t->m_HasSpeedup || t->m_HasSwitch || t->m_HasTune) throw std::runtime_error("Special or read-only layer; editing unsupported");
       // Validate the entire request before applying a single undoable action.
       map->m_EditorHistory.Execute(std::make_shared<CEditorActionTileChanges>(map,g,l,"MCP edit",changes));
       Num(w,"changed_rows",(int)changes.size());
      }
     }
    }
    else throw std::runtime_error("Unknown operation");
    w.WriteAttribute("ok"); w.WriteBoolValue(true);
   }
   catch(const std::exception &error) { w.WriteAttribute("ok"); w.WriteBoolValue(false); Str(w,"error",error.what()); }
   w.EndObject();
   const fs::path temporary=root/(name.substr(0,32)+".tmp_response"), response=root/(name.substr(0,32)+".response");
   { std::ofstream out(temporary,std::ios::binary); out<<w.GetOutputString(); if(!out) throw std::runtime_error("Response write failed"); }
   fs::rename(temporary,response);
   fs::remove(claimed);
   break;
  }
 }
 catch(const std::exception &) { /* A missing/unwritable mailbox must never break the editor. */ }
}
}
