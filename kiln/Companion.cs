using System;
using System.Collections.Generic;
using System.IO.MemoryMappedFiles;
using Kiln;

namespace AutoLootControls;
#pragma warning disable KILNX033
public enum SalvageRarityMode { Common, Uncommon, Rare, Epic, Legendary }

public enum LimitMessagesMode { EveryTenMinutes, OncePerSession, OnlyOnce, Never }

public sealed class LootingOptions
{
    [Comment("How far away loot is picked up for you. Default: 5 m.")]
    [PreviewImage("previews/radius.png")]
    [Range(1, 50, 0.5, Unit = "m")] public double Radius { get; set; } = 5;
    [Comment("Off: Items on the ground stay there.\nOn: Picks up items lying on the ground, such as what defeated enemies drop.")]
    [PreviewImage("previews/loose-loot.png")]
    public bool LooseLoot { get; set; } = true;
    [Comment("Off: You search defeated enemies yourself.\nOn: Searches defeated enemies for you, special items included.")]
    [PreviewImage("previews/corpses.png")]
    public bool Corpses { get; set; } = true;
    [Comment("Off: Chests stay shut. You open them yourself.\nOn: Opens the chests within your radius. For those in the Hollow Halls, see Hollow Halls Chests, and for those behind walls, Chests In Sight Only.\nTakes only what your item list and limits allow. Trapped chests are opened too, which sets off the trap. One that needs a lockpick is opened if you carry one, which uses it up. Other locked chests and your own storage stay shut.")]
    [PreviewImage("previews/chests.png")]
    public bool WorldChests { get; set; } = false;
    [Comment("Off: Leaves the chests in the Hollow Halls to you.\nOn: Opens the chests in the Hollow Halls too.\nNeeds World Chests. Chests that cost Ectoplasm are never opened for you.")]
    [PreviewImage("previews/halls.png")]
    public bool HollowHallsChests { get; set; } = true;
    [Comment("Off: Opens every chest within your radius, also those behind a wall or on another floor.\nOn: Opens only the chests your character could see from where it stands, whichever way you look.\nNeeds World Chests.")]
    [PreviewImage("previews/sight.png")]
    public bool ChestsInSightOnly { get; set; } = false;
    [Comment("Off: Nothing is smashed.\nOn: Smashes barrels, crates, jars and furniture within your radius and picks up what falls out, if your item list and limits allow it.\nNothing in or near a base is touched, not even an abandoned one. Whatever a chest or something else you can use stands on stays whole.")]
    [PreviewImage("previews/smash.png")]
    public bool SmashObjects { get; set; } = false;
    [Comment("Off: Plants and crops stay where they are.\nOn: Picks wild plants, and your crops once they are fully grown.\nYoung ones stay in the ground, and so does everything that needs a tool. Wasp nests are broken open for their honey and wax.")]
    [PreviewImage("previews/harvestables.png")]
    public bool Harvestables { get; set; } = false;
    [Comment("Off: Quest objects, collectibles and one-of-a-kind finds are left for you, also in chests.\nOn: Harvestables and World Chests take them too.\nSome quests are only offered while you have not found their object yet, so taking it early can cost you the quest.")]
    [PreviewImage("previews/finds.png")]
    public bool QuestFinds { get; set; } = false;
    [Comment("Off: Leaves the loot of bosses and elites to you.\nOn: Takes the loot of bosses and elites too.")]
    [PreviewImage("previews/bosses.png")]
    public bool BossesAndElites { get; set; } = true;
    [Comment("Off: Leaves everything inside bases alone, such as your farm.\nOn: Works inside bases too.\nFor something in between, see Harvest Similar.")]
    [PreviewImage("previews/bases.png")]
    public bool InsideBases { get; set; } = true;
    [Comment("Off: You harvest everything in bases yourself.\nOn: When you harvest a plant in a base by hand, all ripe ones of the same kind within your radius are harvested too, even with Harvestables off. The same goes for milk, eggs and wool from tame animals. Your item list and limits apply.\nOnly matters while Inside Bases is off.")]
    [PreviewImage("previews/harvest-similar.png")]
    public bool HarvestSimilar { get; set; } = false;
    [Comment("Off: Auto loot goes on while you tame animals, and picks up bait you threw.\nOn: Auto loot rests while you tame: from taking taming bait in hand until the animal is tamed or you walk away. Thrown bait is left for the animals.\nTaming bait is what you throw to an animal to tame it, such as Cat Food Bait.")]
    [PreviewImage("previews/taming.png")]
    public bool PauseWhileTaming { get; set; } = true;
    [Comment("Leaves gear below this item level where it is. If your salvage settings would turn it into runes, it is picked up and salvaged instead.\n0: Picks up gear of any level.")]
    [PreviewImage("previews/gear-level.png")]
    [Range(0, 60, 1, SoftMax = true)] public int LowestGearLevel { get; set; } = 0;
}

public sealed class LimitsOptions
{
    [Comment("Leaves an item once you have this many, in your backpack and all bases together. Default: 1000 of each item.\n0, all the way left: No limit.\nFor more than 5000, type the number. Not for runes and other currency. Single items: under Items and Limits below.")]
    [PreviewImage("previews/limits.png")]
    [Range(0, 5000, 50, SoftMax = true)] public int YourLimit { get; set; } = 1000;
    [Comment("How often you are told that an item stays because you have enough of it.\nEvery Ten Minutes: Each item once in ten minutes.\nOnce Per Session: Each item once, until you leave the world.\nOnly Once: Each item once, and not again the next time you play.\nNever: No such messages.\nWith the two in the middle, an item is announced again once you are a tenth below its limit.")]
    [PreviewImage("previews/limit-messages.png")]
    public LimitMessagesMode LimitMessages { get; set; } = LimitMessagesMode.OncePerSession;
}

public sealed class SalvageOptions
{
    [Comment("Off: Keeps the gear it picks up.\nOn: Turns gear into runes right after auto loot picks it up, and shows what was salvaged.\nOne-of-a-kind finds are never salvaged. Salvaged gear is gone for good.\nFor gear you already have, see Backpack Too.")]
    [PreviewImage("previews/salvage.png")]
    public bool SalvageGear { get; set; } = false;
    [Comment("Off: Salvages only the gear auto loot picks up.\nOn: Also salvages all other gear in your backpack that fits the rarity and level below, even what you crafted or picked up yourself. Not what you wear, what is in your action bar, what you marked with K in Quick Deposit, tools, or what your item list skips.\nNeeds Salvage Gear. Salvaged gear is gone for good.")]
    [PreviewImage("previews/salvage-backpack.png")]
    public bool BackpackToo { get; set; } = false;
    [Comment("Gear rarer than this is kept.")]
    [PreviewImage("previews/rarity.png")]
    public SalvageRarityMode HighestRarity { get; set; } = SalvageRarityMode.Uncommon;
    [Comment("Gear above this item level is kept.\n0: Gear of every level may be salvaged.")]
    [PreviewImage("previews/level.png")]
    [Range(0, 60, 1, SoftMax = true)] public int HighestItemLevel { get; set; } = 10;
}

public sealed class Preferences
{
[Comment("Off: Nothing is picked up for you.\nOn: Picks up nearby loot for you, as set below.\nThe quick key switches it too. Disable both launcher entries to skip loading next time.")]
    [PreviewImage("previews/auto-loot.png")]
    public bool Enabled { get; set; } = true;
    public LootingOptions Looting { get; set; } = new();
    public LimitsOptions Limits { get; set; } = new();
    public SalvageOptions Salvage { get; set; } = new();
}

#pragma warning restore KILNX033
public sealed class Companion : Mod
{

    static readonly string Id = "auto-loot", Title = "Greeneye's Autoloot";
    internal record Field(Func<Preferences,int> Read, Action<Preferences,int> Write, int Min, int Max);
    internal static readonly Field[] Fields = {
new(s=>s.Enabled?1:0,(s,v)=>s.Enabled=v!=0,0,1),
        new(s=>(int)Math.Round(s.Looting.Radius*10),(s,v)=>s.Looting.Radius=v/10.0,10,500),
        new(s=>s.Looting.LooseLoot?1:0,(s,v)=>s.Looting.LooseLoot=v!=0,0,1),
        new(s=>s.Looting.Corpses?1:0,(s,v)=>s.Looting.Corpses=v!=0,0,1),
        new(s=>s.Looting.Harvestables?1:0,(s,v)=>s.Looting.Harvestables=v!=0,0,1),
        new(s=>s.Looting.BossesAndElites?1:0,(s,v)=>s.Looting.BossesAndElites=v!=0,0,1),
        new(s=>s.Looting.InsideBases?1:0,(s,v)=>s.Looting.InsideBases=v!=0,0,1),
        new(s=>s.Limits.YourLimit<=0?100000:s.Limits.YourLimit,(s,v)=>s.Limits.YourLimit=v>=100000?0:v,1,100000),
        new(s=>s.Salvage.SalvageGear?1:0,(s,v)=>s.Salvage.SalvageGear=v!=0,0,1),
        new(s=>(int)s.Salvage.HighestRarity,(s,v)=>s.Salvage.HighestRarity=(SalvageRarityMode)v,0,4),
        new(s=>s.Salvage.HighestItemLevel,(s,v)=>s.Salvage.HighestItemLevel=v,0,255),
        new(s=>s.Looting.WorldChests?1:0,(s,v)=>s.Looting.WorldChests=v!=0,0,1),
        new(s=>s.Looting.LowestGearLevel,(s,v)=>s.Looting.LowestGearLevel=v,0,255),
        new(s=>s.Looting.SmashObjects?1:0,(s,v)=>s.Looting.SmashObjects=v!=0,0,1),
        new(s=>s.Looting.HollowHallsChests?1:0,(s,v)=>s.Looting.HollowHallsChests=v!=0,0,1),
        new(s=>s.Looting.QuestFinds?1:0,(s,v)=>s.Looting.QuestFinds=v!=0,0,1),
        new(s=>s.Salvage.BackpackToo?1:0,(s,v)=>s.Salvage.BackpackToo=v!=0,0,1),
        new(s=>s.Looting.HarvestSimilar?1:0,(s,v)=>s.Looting.HarvestSimilar=v!=0,0,1),
        new(s=>s.Looting.PauseWhileTaming?1:0,(s,v)=>s.Looting.PauseWhileTaming=v!=0,0,1),
        new(s=>s.Looting.ChestsInSightOnly?1:0,(s,v)=>s.Looting.ChestsInSightOnly=v!=0,0,1),
        new(s=>(int)s.Limits.LimitMessages,(s,v)=>s.Limits.LimitMessages=(LimitMessagesMode)v,0,3)
    };
    internal static readonly (string id,string label)[] Actions = {
("Open","Open the settings window"),
        ("Quick","Auto loot on or off"),
        ("Mark","Leave or take the item pointed at in the backpack")
    };
    readonly List<KeyBinding> keys = new();
    readonly List<int> defaults = new();
    readonly int[] last = new int[Fields.Length];
    MemoryMappedFile? file;
    MemoryMappedViewAccessor view = null!;
    ModConfig<Preferences> config = null!;
    long next;
    bool initial = true;
    string written = "";

    public override void OnLoad()
    {
        config=Config.Register<Preferences>(ConfigKind.Client);
        for(int i=0;i<Fields.Length;i++) last[i]=Fields[i].Read(config.Value);
        bool off=last[0]==0;
        int[] saved=LoadSynced();
        ApplySynced(last,saved);
        
        
        file=MemoryMappedFile.CreateOrOpen(@"Local\Greeneye."+Id+".Controls.1."+Environment.ProcessId,1536);
        view=file.CreateViewAccessor(0,1536);
        // A fault-disabled instance can leave its mapping alive until GC.
        // Discard pending requests and key overrides before the new handshake.
        view.WriteArray(0,new byte[1536],0,1536);
        if(off) view.Write(132,1);
        Context.Tick.Pre+=Tick;
        items=new ItemsPage(Id);
    }

    internal static string DefaultKey(int k)
    {
        // Kiln reserves primary mouse clicks for its UI. An empty Kiln
        // binding inherits the native gesture until a replacement is chosen.
        if (k == 0 || (k & 255) is 1 or 2) return "None";
        uint vk = (uint)(k & 255);
        int mods = k >> 8;
        if (vk == 0) {
            int bit = mods & -mods;
            vk = bit == 1 ? 17u : bit == 2 ? 16u : 18u;
            mods &= ~bit;
        }
        string text=new KeyChord(vk,(KeyMods)mods).ToString();
        try { KeyChord.Parse(text); return text; }
        catch(FormatException){ return "None"; }
    }

    internal static int Keyboard(KeyChord c)
    {
        if (c.VirtualKey > 255) return 0; // wheel events belong to map zoom
        int mod = c.VirtualKey switch { 16 => 2, 17 => 1, 18 => 4, _ => 0 };
        return 1 + ((mod == 0 ? (int)c.VirtualKey : 0) | (((int)c.Mods | mod) << 8));
    }

    internal static int Pad(KeyChord c)
    {
        if (!c.IsPad) return 0;
        int bits = 1 << ((int)c.VirtualKey-0x200);
        if ((c.Mods & KeyMods.PadLB)!=0) bits |= 0x100;
        if ((c.Mods & KeyMods.PadRB)!=0) bits |= 0x200;
        if ((c.Mods & KeyMods.PadLT)!=0) bits |= 0x10000;
        if ((c.Mods & KeyMods.PadRT)!=0) bits |= 0x20000;
        return bits;
    }

    internal static bool Sync(MemoryMappedViewAccessor view, Preferences prefs, int[] last, bool initial, bool separateColor=false)
    {
        bool dirty=false;
        for(int i=0;i<Fields.Length;i++){
            if(separateColor && i>=6 && i<=8)continue;
            var f=Fields[i];
            int want=f.Read(prefs), offset=4*(i<8 ? i+1 : i+2);
            if(want!=last[i] || (initial && i==0 && want==0) ||
               (initial && Id=="continue" && i==1 && want==1)){ // a hidden address stays hidden
                view.Write(128+offset,Math.Clamp(want,f.Min,f.Max)-f.Min+1);
                last[i]=want;
            } else if(view.ReadInt32(128+offset)==0){
                int got=view.ReadInt32(offset);
                if(got==want || got<f.Min || got>f.Max)continue;
                f.Write(prefs,got);
                last[i]=got;
                dirty=true;
            }
        }
        return dirty;
    }

    // The values the native mod last confirmed, kept between game starts in this mod's Kiln data
    // folder. A setting changed in the Kiln launcher while the game was closed differs from them,
    // so the first sync sends it to the mod; a setting that did not change in Kiln follows the
    // mod's own file, as before. With no file yet (first start of this version) the mod's file
    // wins for every setting, so existing settings and hand edits stay.
    const string SyncedHeader = "synced 1";
    string SyncedPath => System.IO.Path.Combine(Context.DataDirectory,"synced-"+PathKey(config.FilePath)+".txt");
    // One memory per settings file: Kiln profiles keep their own settings but share the data folder.
    internal static string PathKey(string path)
    {
        uint h=2166136261;
        foreach(char c in path.ToUpperInvariant()) h=(h^c)*16777619;
        return h.ToString("x8");
    }

    internal static int[] ParseSynced(string text)
    {
        var parts=text.Split((char[]?)null,StringSplitOptions.RemoveEmptyEntries);
        if(parts.Length<2 || parts[0]+" "+parts[1]!=SyncedHeader) return Array.Empty<int>();
        var values=new int[parts.Length-2];
        for(int i=0;i<values.Length;i++)
            if(!int.TryParse(parts[i+2],out values[i])) return Array.Empty<int>();
        return values;
    }

    internal static void ApplySynced(int[] last, int[] saved)
    {
        for(int i=0;i<last.Length && i<saved.Length;i++)
            if(saved[i]>=Fields[i].Min && saved[i]<=Fields[i].Max) last[i]=saved[i];
    }

    // null while a request still waits for the mod's answer: only confirmed values are kept.
    internal static string? Synced(MemoryMappedViewAccessor view, int[] last, List<int>? extra=null)
    {
        for(int i=0;i<last.Length;i++){
            int offset=4*(i<8 ? i+1 : i+2); // the same slots as Sync
            if(view.ReadInt32(128+offset)!=0) return null;
        }
        var values=new List<int>(last);
        if(extra!=null) values.AddRange(extra);
        return SyncedHeader+" "+string.Join(" ",values);
    }

    int[] LoadSynced()
    {
        try{
            var path=SyncedPath;
            if(!System.IO.File.Exists(path)) return Array.Empty<int>();
            written=System.IO.File.ReadAllText(path).Trim();
            return ParseSynced(written);
        }catch(Exception e){ Log.Warn("Could not read the last synced settings: "+e.Message); return Array.Empty<int>(); }
    }

    void SaveSynced()
    {
        var extra=new List<int>();
        
        string? text=Synced(view,last,extra);
        if(text==null || text==written) return;
        try{ System.IO.Directory.CreateDirectory(Context.DataDirectory); System.IO.File.WriteAllText(SyncedPath,text); written=text; }
        catch(Exception e){ Log.Warn("Could not keep the synced settings: "+e.Message); written=text; }
    }

#pragma warning disable KILNX033
    /// The player's item list and the limits of single items, under the settings. The list is the native mod's and its server's:
    /// what is clicked here goes to it as a line, and the page shows what it says the list is then (AutoLoot/src/kiln_items.cpp).
    internal sealed class ItemsPage : IDisposable
    {
        internal const int Size=65536, Wishes=64, Text=4096, NoWorld=1, Asking=2, There=3, NoAnswer=4, Old=5;
        const long None=20001; // above the stepper's highest: no limit
        internal sealed class List
        {
            public bool Skip=true;
            public long Default=1000;
            public readonly Dictionary<string,string> Words=new();
            public readonly List<(int id,string name)> Categories=new(), Free=new(); // on the list, and not
            public readonly List<uint> Items=new();
            public readonly HashSet<uint> Except=new(), Loot=new();
            public readonly Dictionary<uint,long> Limits=new();
            public readonly List<(uint item,long have,long limit)> Full=new(); // stays: the player has enough of it
            public readonly Dictionary<uint,int> Kinds=new(); // the items that count as another category than the game's; 0: nothing to pick up
            public readonly List<(int id,string name)> Order=new(); // all categories, as the mod's own window has them
        }

        /// The game's items by name, under the mod's categories, with a search. Kiln's own picker has the game's raw categories
        /// (a grasshopper is ammunition there) and also finds what is only in an item's internal name ("grass" in an axe's).
        internal sealed class Picker
        {
            readonly UiScrollList rows=new();
            readonly List<(GameItemEntry? item,string caption,int count)> shown=new();
            string search="";
            (List list,string search,long revision,int picked) made;
            public bool Searching => search.Length>0;
            public uint Picked;

            internal static bool Matches(string name, string search)
            {
                foreach(string word in search.Split(' ',StringSplitOptions.RemoveEmptyEntries))
                    if(System.Globalization.CultureInfo.CurrentCulture.CompareInfo.IndexOf(name,word,System.Globalization.CompareOptions.IgnoreCase|System.Globalization.CompareOptions.IgnoreNonSpace)<0)return false;
                return true;
            }

            void Fill(List list, int picked, Func<GameItemEntry,bool> offered)
            {
                var now=(list,search,GameItemCatalog.Revision,picked);
                if(ReferenceEquals(made.list,list) && made.search==search && made.revision==now.Revision && made.picked==picked)return;
                made=now;
                shown.Clear();
                var captions=new List<int>();
                var kinds=new Dictionary<int,List<GameItemEntry>>();
                foreach(var e in GameItemCatalog.Named){
                    if(!Matches(e.DisplayName,search) || !offered(e))continue;
                    int kind=Kind(list,e);
                    if(!kinds.TryGetValue(kind,out var those))kinds[kind]=those=new();
                    those.Add(e);
                }
                foreach(var (id,name) in list.Order){
                    if(!kinds.TryGetValue(id,out var those))continue;
                    captions.Add(shown.Count);
                    shown.Add((null,name,those.Count));
                    those.Sort((a,b)=>string.Compare(a.DisplayName,b.DisplayName,StringComparison.CurrentCultureIgnoreCase));
                    foreach(var e in those)shown.Add((e,"",0));
                }
                rows.SetCaptions(captions);
                if(rows.Selected>=shown.Count || (rows.Selected>=0 && shown[rows.Selected].item is null))rows.ScrollToTop();
            }

            /// True: Picked was clicked. picked: how many are chosen already (the list is made again when that changes).
            public bool Draw(UiDraw ui, string id, List list, int picked, string hint, string nothing, Func<GameItemEntry,bool> offered)
            {
                if(ui.SearchField("##"+id+".search",ref search,hint,new(){Width=-1}))rows.ScrollToTop();
                bool enter=ui.LastWidget.Submitted, hit=false;
                Fill(list,picked,offered);
                if(shown.Count==0){
                    _=ui.InfoLine(nothing);
                    return false;
                }
                if(enter && rows.Selected>=0 && rows.Selected<shown.Count && shown[rows.Selected].item is {} chosen){Picked=chosen.Id.Value;hit=true;}
                if(rows.Begin(ui,id+".list",shown.Count,56)){
                    foreach(int i in rows.Visible){
                        if(i<0 || i>=shown.Count)continue;
                        var (item,caption,count)=shown[i];
                        if(item is null){ui.ListCaption(caption,count.ToString(System.Globalization.CultureInfo.CurrentCulture));continue;}
                        if(ui.ListRow("##"+id+".item"+item.Id.Value,new UiRowContent{Title=item.DisplayName,Icon=Ui.ItemImage(item.Id)},new(){Selected=i==rows.Selected})){
                            rows.Selected=i;
                            Picked=item.Id.Value;
                            hit=true;
                        }
                    }
                    rows.End();
                }
                return hit;
            }
        }
        readonly object gate=new();
        readonly MemoryMappedFile file;
        readonly MemoryMappedViewAccessor view;
        readonly IDisposable page;
        readonly UiKit kit=new();
        readonly Picker adding=new(), limiting=new();
        readonly UiScrollList rows=new(), full=new();
        readonly Queue<string> wishes=new();
        readonly Dictionary<uint,long> changed=new(); // shown until the mod has answered
        readonly List<uint> picked=new();             // for a limit of their own; without one yet they are only here
        List list=new();
        int state, serial, tab;
        bool closed;
        float edge; // the left edge of the form

        public ItemsPage(string id)
        {
            file=MemoryMappedFile.CreateOrOpen(@"Local\Greeneye."+id+".Items.1."+Environment.ProcessId,Size);
            view=file.CreateViewAccessor(0,Size);
            view.WriteArray(0,new byte[Wishes],0,Wishes); // an earlier page of this process may have left something
            view.Write(0,1);
            page=Ui.AddConfigPage(id+"-controls",Draw);
        }

        public void Dispose()
        {
            lock(gate){
                if(closed)return;
                closed=true;
                page.Dispose();
                view.Write(0,0);
                view.Dispose();
                file.Dispose();
            }
        }

        internal static List Read(string text)
        {
            var list=new List();
            foreach(string line in text.Split('\n')){
                string[] w=line.Split(' ',3);
                switch(w[0]){
                case "text" when w.Length==3: list.Words[w[1]]=w[2]; break;
                case "mode": list.Skip=w[1]=="skip"; break;
                case "category" or "free" when w.Length==3:
                    var kind=(int.Parse(w[1]),w[2]);
                    (w[0]=="free"?list.Free:list.Categories).Add(kind);
                    list.Order.Add(kind);
                    break;
                case "full" when w.Length==3:
                    string[] n=w[2].Split(' ');
                    list.Full.Add((uint.Parse(w[1]),long.Parse(n[0]),long.Parse(n[1])));
                    break;
                case "kind" when w.Length==3: foreach(string id in w[2].Split(' '))list.Kinds[uint.Parse(id)]=int.Parse(w[1]); break;
                case "item": list.Items.Add(uint.Parse(w[1])); break;
                case "except": list.Except.Add(uint.Parse(w[1])); break;
                case "limit" when w.Length==3: list.Limits[uint.Parse(w[1])]=long.Parse(w[2]); break;
                case "default": list.Default=long.Parse(w[1]); break;
                case "loot": foreach(string id in line.Split(' ')[1..])list.Loot.Add(uint.Parse(id)); break;
                }
            }
            return list;
        }

        // The stepper's value as a limit: 0 is none, and from none it comes down to the highest step.
        internal static long Limit(long before, long after) => after<None ? after : after<before ? None-1 : 0;

        void Exchange()
        {
            view.Write(4,(int)Environment.TickCount64); // looked at
            if(view.ReadInt32(16)==view.ReadInt32(8)){  // the last wish is done
                if(wishes.Count>0){
                    var bytes=System.Text.Encoding.UTF8.GetBytes(string.Join('\n',wishes));
                    wishes.Clear();
                    view.WriteArray(Wishes,bytes,0,Math.Min(bytes.Length,Text-Wishes));
                    view.Write(12,Math.Min(bytes.Length,Text-Wishes));
                    System.Threading.Thread.MemoryBarrier();
                    view.Write(8,view.ReadInt32(8)+1);
                    return;
                }
            } else return; // what the list says now may be from before it
            int now=view.ReadInt32(20);
            if((now&1)!=0)return; // being written
            if(now==serial){changed.Clear();return;}
            int told=view.ReadInt32(24), length=view.ReadInt32(28);
            var data=new byte[Math.Clamp(length,0,Size-Text)];
            view.ReadArray(Text,data,0,data.Length);
            System.Threading.Thread.MemoryBarrier();
            if(view.ReadInt32(20)!=now)return;
            serial=now;
            state=told;
            list=Read(System.Text.Encoding.UTF8.GetString(data));
            changed.Clear();
        }

        // The category an item counts as: the game's, or what the mod says it is (KindOf in AutoLoot/src/filters.h).
        internal static int Kind(List list, GameItemEntry e) => list.Kinds.TryGetValue(e.Id.Value,out int kind)?kind:e.Category is {} c?(int)c:-1;

        // Before anything is searched for, only what is known to come from loot; a search finds every item.
        bool CanAdd(GameItemEntry e) => (adding.Searching || list.Loot.Count==0 || list.Loot.Contains(e.Id.Value)) &&
            !list.Items.Contains(e.Id.Value) && (list.Except.Contains(e.Id.Value) || !list.Categories.Exists(c=>c.id==Kind(list,e)));
        bool CanLimit(GameItemEntry e) => (limiting.Searching || list.Loot.Count==0 || list.Loot.Contains(e.Id.Value)) &&
            !list.Limits.ContainsKey(e.Id.Value) && !picked.Contains(e.Id.Value);

        string Word(string key) => list.Words.TryGetValue(key,out var text) ? text : "";
        static string Name(uint item) => GameItemCatalog.Get(new ItemId(item))?.DisplayName ?? "Item "+item;
        static int ByName(uint a, uint b) => string.Compare(Name(a),Name(b),StringComparison.CurrentCultureIgnoreCase);

        void Draw(UiDraw ui)
        {
            lock(gate){
                if(closed)return;
                Exchange();
                edge=ui.Cursor.ScreenX;
                if(state==0 || !UiWidgets.Available)return; // no Auto Loot, or one without this page
                ui.SectionDivider(Word("title"));
                if(state!=There){
                    _=ui.InfoLine(Word(state switch{NoWorld=>"noworld",Asking=>"asking",Old=>"old",_=>"noanswer"}));
                    return;
                }
                ui.TabStrip("##al.tabs",[Word("pick"),Word("limits")],ref tab);
                if(tab==0)DrawList(ui);
                else DrawLimits(ui);
            }
        }

        // What comes after the tabs would start a little left of the form's own rows, and be cut off there.
        void Edge(UiDraw ui) => kit.Begin(ui).At(edge,ui.Cursor.ScreenY);
        void Divider(UiDraw ui,string caption) { Edge(ui); ui.SectionDivider(caption); }
        void Info(UiDraw ui,string text) { Edge(ui); _=ui.InfoLine(text); }

        const float Around=62; // what a box keeps free above and below its rows
        // Boxes of a set height: the form they stand in scrolls by itself.
        bool Box(UiDraw ui,string id,float units) { Edge(ui); return ui.BeginChild(id,0,units*ui.Scale); }

        void DrawList(UiDraw ui)
        {
            int mode=list.Skip?0:1;
            Edge(ui);
            if(ui.Dropdown("##al.mode",ref mode,[Word("skip"),Word("only")],new(){Width=460}) && mode!=(list.Skip?0:1))wishes.Enqueue("turn");
            int count=list.Categories.Count+list.Items.Count;
            Divider(ui,Word(list.Skip?"skiplist":"onlylist")+(count>0?" ("+count+")":""));
            if(count==0)Info(ui,Word(list.Skip?"emptyskip":"emptyonly"));
            else {
                const float row=60;
                var items=new List<uint>(list.Items);
                items.Sort(ByName);
                if(Box(ui,"##al.list",Math.Min(count,6.5f)*row+Around) && rows.Begin(ui,"##al.rows",count,row)){
                    foreach(int i in rows.Visible){
                        if(i<0 || i>=count)continue;
                        bool category=i<list.Categories.Count;
                        uint item=category?0:items[i-list.Categories.Count];
                        var what=category?list.Categories[i]:default;
                        var content=new UiRowContent{Title=category?what.name:Name(item),Icon=category?null:Ui.ItemImage(new ItemId(item)),SmallIcon=category,Trailing=Word("remove")};
                        if(ui.ListRow(category?"##al.c"+what.id:"##al.i"+item,content,new(){Selected=i==rows.Selected})){
                            rows.Selected=i;
                            wishes.Enqueue(category?"category "+what.id:"remove "+item);
                        }
                    }
                    rows.End();
                }
                ui.EndChild();
            }
            if(list.Full.Count>0){ // wanted, but the player has enough of it; a click takes its limit away
                Divider(ui,Word("full"));
                var items=new List<(uint item,long have,long limit)>(list.Full);
                items.Sort((a,b)=>ByName(a.item,b.item));
                if(Box(ui,"##al.full",Math.Min(items.Count,4.5f)*60+Around) && full.Begin(ui,"##al.fullrows",items.Count,60)){
                    foreach(int i in full.Visible){
                        if(i<0 || i>=items.Count)continue;
                        var (item,have,limit)=items[i];
                        if(ui.ListRow("##al.f"+item,new UiRowContent{Title=Name(item)+"   "+have+" / "+limit,Icon=Ui.ItemImage(new ItemId(item)),Trailing=Word("none")},new(){Selected=i==full.Selected})){
                            full.Selected=i;
                            wishes.Enqueue("limit "+item+" 0");
                        }
                    }
                    full.End();
                }
                ui.EndChild();
            }
            if(list.Free.Count>0){ // a click puts all of a category on the list
                Divider(ui,Word("addkind"));
                Edge(ui);
                var k=kit.Begin(ui);
                var c=ui.Cursor;
                float x=c.ScreenX, y=c.ScreenY, left=x, right=x+c.AvailWidth, gap=k.U(8), high=0;
                foreach(var (id,name) in list.Free){
                    var size=k.ButtonSize(name,true);
                    if(x>left && x+size.Width>right){x=left;y+=high+gap;}
                    if(k.ButtonAt(x,y,name+"##al.k"+id,UiButtonKind.Secondary,new(){Compact=true}))wishes.Enqueue("category "+id);
                    x+=size.Width+gap;
                    high=size.Height;
                }
                k.At(left,y+high);
                ui.Space(1,1);
            }
            Divider(ui,Word("add"));
            if(Box(ui,"##al.add",420) && adding.Draw(ui,"al.adding",list,0,Word("search"),Word("nothing"),CanAdd))wishes.Enqueue("add "+adding.Picked);
            ui.EndChild();
        }

        void DrawLimits(UiDraw ui)
        {
            var own=new List<uint>(list.Limits.Keys);
            foreach(uint item in picked)if(!own.Contains(item))own.Add(item);
            if(own.Count==0)Info(ui,Word("limithelp"));
            else {
                own.Sort(ByName);
                const float row=64;
                bool tall=own.Count>6;
                if(!tall || Box(ui,"##al.own",6.5f*row+Around)){
                    if(!tall)Edge(ui);
                    var k=kit.Begin(ui);
                    string plain=Word("default"), none=Word("none");
                    float buttons=k.ButtonSize(plain,true).Width, gap=k.U(12), icon=k.U(48), scroll=k.U(tall?24:12);
                    var c=ui.Cursor;
                    float x=c.ScreenX, y=c.ScreenY, right=x+c.AvailWidth-scroll;
                    foreach(uint item in own){
                        long at=changed.TryGetValue(item,out long to)?to:list.Limits.TryGetValue(item,out long set)?set:-1;
                        bool standard=at<0;
                        if(standard)at=list.Default;
                        long value=at==0?None:at, before=value;
                        string text=at==0?none:at.ToString();
                        var look=new UiStepperOptions{Text=text,Compact=true,PlateWidth=130};
                        float width=k.StepperWidth(text,look), left=right-buttons-gap-width, top=y+k.U((row-40)/2);
                        if(Ui.ItemImage(new ItemId(item)) is {} image){
                            k.At(x,y+(k.U(row)-icon)/2);
                            ui.Image(image,icon,icon);
                        }
                        float line=k.LineHeight(GameTextStyle.UiBody);
                        k.Text(x+icon+gap,y+(k.U(row)-line)/2,k.Fit(Name(item),GameTextStyle.UiBody,0,left-x-icon-2*gap),GameTextStyle.UiBody);
                        if(k.Stepper("al.limit"+item,left,top,ref value,1,None,look)){
                            changed[item]=Limit(before,value);
                            wishes.Enqueue("limit "+item+" "+changed[item]);
                            if(!picked.Contains(item))picked.Add(item);
                        }
                        if(k.ButtonAt(right-buttons,top,plain+"##al.reset"+item,UiButtonKind.Secondary,new(){Compact=true,Disabled=standard,Width=buttons/k.Scale})){
                            changed[item]=-1;
                            wishes.Enqueue("reset "+item);
                            if(!picked.Contains(item))picked.Add(item);
                        }
                        y+=k.U(row);
                    }
                    k.At(x,y);
                    ui.Space(1,1);
                }
                if(tall)ui.EndChild();
            }
            Divider(ui,Word("add"));
            if(Box(ui,"##al.more",420) && limiting.Draw(ui,"al.limiting",list,picked.Count,Word("search"),Word("nothing"),CanLimit) && !picked.Contains(limiting.Picked))
                picked.Add(limiting.Picked);
            ui.EndChild();
        }
    }
#pragma warning restore KILNX033
    ItemsPage? items;

    void Tick(in TickInfo tick)
    {
        long now=Environment.TickCount64;
        if(now<next)return;
        next=now+150;
        if(view.ReadInt32(0)!=1)return;
        bool dirty=Sync(view,config.Value,last,initial,Id=="radiance");
        
        initial=false;
        if(dirty)config.Save();
        SaveSynced();
        while(keys.Count<Actions.Length){
            int i=keys.Count;
            var a=Actions[i];
            int code=view.ReadInt32(256+i*4);
            var bytes=new byte[128];
            view.ReadArray(1024+i*128,bytes,0,128);
            string extra=System.Text.Encoding.UTF8.GetString(bytes).TrimEnd('\0');
            string primary=DefaultKey(code);
            extra=extra.Replace("Pad:","").Replace("NoPad","").TrimEnd(',', ' ');
            if(primary=="None" && code!=0){
                string native=(code==513?"Shift+Mouse1":"native key");
                extra=native+(extra.Length>0?", "+extra:"");
            }
            string label=a.label+(extra.Length>0?" ("+extra+")":"");
            var key=KeyBindings.Register(Id+"."+a.id,primary,null,label,Title);
            keys.Add(key);
            defaults.Add(primary=="None"?0:code);
        }
        for(int i=0;i<keys.Count;i++){
            var key=keys[i];
            int k=Keyboard(key.KeyboardKey);
            view.Write(512+i*4,k==defaults[i]+1?0:k);
            view.Write(768+i*4,Pad(key.PadKey));
        }
    }

    public override void OnUnload()
    {
        Context.Tick.Pre-=Tick;
        items?.Dispose();
        items=null;
        foreach(var key in keys)key.Dispose();
        keys.Clear();
        defaults.Clear();
        view?.Dispose();
        file?.Dispose();
        initial=true;
    }
}


