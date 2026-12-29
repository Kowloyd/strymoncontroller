#include "Pages.h"

namespace ui
{
using namespace juce;
using namespace sdc;

LibraryPage::LibraryPage (DualControlProcessor& p) : Page (p)
{
    static constexpr const char* names[]{ "TimeLine slots (200)", "BigSky slots (300)", "Plugin presets", "Preset dumps" };
    for (int i = 0; i < 4; ++i)
    {
        auto* b = tabs.add (new TextButton (names[i]));
        b->onClick = [this, i]
        {
            setTab (Tab (i));
        };
        addAndMakeVisible (b);
    }
    styleEditor (search, "Search name, tag, note, slot");
    styleEditor (name, "Name");
    styleEditor (category, "Category");
    styleEditor (tags, "Tags, separated by commas");
    styleEditor (notes, "Notes");
    notes.setMultiLine (true);
    for (auto* e : { &search, &name, &category, &tags, &notes })
        addAndMakeVisible (e);
    search.onTextChange = [this]
    {
        reload();
    };
    for (auto* e : { &name, &category, &tags, &notes })
        e->onTextChange = [this]
        {
            storeEditor();
        };
    for (auto* t : { &favourite, &onlyFavourites, &onlyNamed })
        addAndMakeVisible (t);
    favourite.onClick = [this]
    {
        storeEditor();
    };
    onlyFavourites.onClick = onlyNamed.onClick = [this]
    {
        reload();
    };
    list.setModel (this);
    list.setRowHeight (30);
    list.setOutlineThickness (1);
    addAndMakeVisible (list);
    load = &button ("Load", [this] { activate(); });
    save = &button ("Save current as new",
                    [this]
                    {
                        core.savePreset ({ "New preset", "", "", {}, false });
                        reload();
                        list.selectRow (int (items.size()) - 1);
                    });
    overwrite =
        &button ("Overwrite",
                 [this]
                 {
                     const int id = item();
                     confirm (*this, "Overwrite this preset?", "Its stored configuration will be replaced by the current one.",
                              "Overwrite", [this, id] { core.overwritePreset (id); });
                 });
    duplicate = &button ("Duplicate",
                         [this]
                         {
                             const int id = item();
                             core.withLibrary ([&] (auto& pr, auto&) { return pr.duplicate (id); });
                             core.touchLibrary();
                             reload();
                         });
    remove = &button ("Delete",
                      [this]
                      {
                          const int id = item();
                          confirm (*this, "Delete this entry?", "This cannot be undone.", "Delete",
                                   [this, id]
                                   {
                                       core.withLibrary (
                                           [&] (auto& pr, auto& l)
                                           {
                                               if (tab == pluginPresets)
                                                   pr.remove (id);
                                               else if (tab == dumps && size_t (id) < l.captures().size())
                                                   l.captures().erase (l.captures().begin() + id);
                                               return 0;
                                           });
                                       core.touchLibrary();
                                       reload();
                                   });
                      });
    exportB =
        &button ("Export...",
                 [this]
                 {
                     const int id = item();
                     if (tab == pluginPresets)
                     {
                         const auto t = core.withLibrary ([&] (auto& pr, auto&) { return pr.exportPreset (id).dump (true); });
                         saveTextFile (chooser, "Export preset", "preset.sdcpreset", { t.data(), t.size() });
                     }
                     else if (tab == dumps)
                     {
                         const auto b =
                             core.withLibrary ([&] (auto&, auto& l) { return SysExManager::toSyx (l.captures()[size_t (id)]); });
                         saveTextFile (chooser, "Export dump", "dump.syx", { b.data(), b.size() });
                     }
                 });
    importB = &button ("Import...",
                       [this]
                       {
                           openTextFile (chooser, "Import preset", "*.sdcpreset;*.json",
                                         [safe = SafePointer (this)] (std::string t)
                                         {
                                             if (! safe)
                                                 return;
                                             auto j = Json::tryParse (t);
                                             const int id = j ? safe->core.withLibrary ([&] (auto& pr, auto&)
                                                                                        { return pr.importPreset (*j); })
                                                              : -1;
                                             if (id < 0)
                                                 notify (*safe, "Not imported", "This is not a preset file.");
                                             else
                                             {
                                                 safe->core.touchLibrary();
                                                 safe->reload();
                                             }
                                         });
                       });
    backup = &button ("Back up library...",
                      [this]
                      {
                          const auto t = StateManager::wrap ("library", core.libraryJson());
                          saveTextFile (chooser, "Back up library", "library-backup.json", { t.data(), t.size() });
                      });
    restore = &button (
        "Restore...",
        [this]
        {
            openTextFile (
                chooser, "Restore library", "*.json",
                [safe = SafePointer (this)] (std::string t)
                {
                    if (! safe)
                        return;
                    std::string e;
                    if (auto j = StateManager::unwrap ("library", t, e))
                        confirm (*safe, "Replace the library?",
                                 "Names, notes, plugin presets and dumps are replaced by the backup. The pedals are not touched.",
                                 "Replace",
                                 [safe, j = *j]
                                 {
                                     if (safe)
                                     {
                                         safe->core.loadLibrary (j);
                                         safe->core.touchLibrary();
                                         safe->reload();
                                     }
                                 });
                    else
                        notify (*safe, "Not restored", utf (e));
                });
        });
    snapshot = &button (
        "Store known values here",
        [this]
        {
            core.storeSlotSnapshot (device());
            loadEditor();
        },
        "Keeps a copy of the active slot's CC values on this computer");
    record = &button ("Record dump",
                      [this]
                      {
                          if (state.sysexRecording)
                          {
                              if (! core.finishSysEx())
                                  notify (*this, "Nothing recorded",
                                          "No SysEx arrived. Start the dump on the pedal: GLOBLS > PR DMP.");
                              reload();
                          }
                          else
                          {
                              PopupMenu m;
                              m.addItem (1, "From TimeLine");
                              m.addItem (2, "From BigSky");
                              m.setLookAndFeel (&getLookAndFeel());
                              m.showMenuAsync (PopupMenu::Options().withTargetComponent (record),
                                               [safe = SafePointer (this)] (int r)
                                               {
                                                   if (safe && r > 0)
                                                   {
                                                       safe->recordDevice = r == 1 ? DeviceId::timeline : DeviceId::bigsky;
                                                       safe->core.armSysEx (
                                                           safe->recordDevice,
                                                           (r == 1 ? "TimeLine dump " : "BigSky dump ") +
                                                               Time::getCurrentTime().formatted ("%Y-%m-%d %H.%M").toStdString());
                                                   }
                                               });
                          }
                      });
    replay = &button ("Send to pedal",
                      [this]
                      {
                          const int id = item();
                          confirm (*this, "Send this dump to the pedal?",
                                   "The recorded bytes are played back unchanged. This can overwrite presets stored in the "
                                   "pedal, and this function has not been verified on real hardware.",
                                   "Send",
                                   [this, id]
                                   {
                                       if (! core.replaySysEx (size_t (id)))
                                           notify (*this, "Not sent", "The pedal this dump came from has no open MIDI port.");
                                   });
                      });
    info = &label ("", 13);
    info->setJustificationType (Justification::topLeft);
    setTab (timelineSlots);
}

int LibraryPage::item() const
{
    const int r = list.getSelectedRow();
    return isPositiveAndBelow (r, int (items.size())) ? items[size_t (r)] : -1;
}

void LibraryPage::setTab (Tab t)
{
    tab = t;
    for (int i = 0; i < 4; ++i)
        tabs[i]->setToggleState (i == t, dontSendNotification);
    const bool hw = t <= bigskySlots, pr = t == pluginPresets, du = t == dumps;
    onlyNamed.setVisible (hw);
    snapshot->setVisible (hw);
    for (auto* b : { save, overwrite, duplicate, importB })
        b->setVisible (pr);
    remove->setVisible (! hw);
    exportB->setVisible (! hw);
    load->setVisible (! du);
    load->setButtonText (hw ? "Select on pedal" : "Load");
    record->setVisible (du);
    replay->setVisible (du);
    for (Component* c : std::initializer_list<Component*>{ &category, &tags, &notes, &favourite })
        c->setVisible (! du);
    list.deselectAllRows();
    reload();
    list.selectRow (0);
    resized();
}

void LibraryPage::reload()
{
    const int keep = item();
    LibraryQuery q{ search.getText().trim().toStdString(), "", "", onlyFavourites.getToggleState() };
    items = core.withLibrary (
        [&] (PresetManager& p, PresetLibrarian& l)
        {
            if (tab == pluginPresets)
                return p.search (q);
            if (tab == dumps)
            {
                std::vector<int> r;
                for (int i = 0; i < int (l.captures().size()); ++i)
                    if (utf (l.captures()[size_t (i)].name).containsIgnoreCase (search.getText().trim()))
                        r.push_back (i);
                return r;
            }
            return l.search (device(), q, ! onlyNamed.getToggleState());
        });
    list.updateContent();
    if (const auto it = std::find (items.begin(), items.end(), keep); it != items.end())
        list.selectRow (int (it - items.begin()));
    revision = core.libraryRevision();
    loadEditor();
    list.repaint();
}

LibraryMeta* LibraryPage::meta (PresetManager& p, PresetLibrarian& l)
{
    const int i = item();
    if (i < 0 || tab == dumps)
        return nullptr;
    return tab == pluginPresets ? p.editMeta (i) : &l.edit (device(), i).meta;
}

void LibraryPage::loadEditor()
{
    const ScopedValueSetter<bool> guard (loading, true);
    String text;
    const int i = item();
    core.withLibrary (
        [&] (PresetManager& p, PresetLibrarian& l)
        {
            LibraryMeta m;
            if (i >= 0 && tab == dumps)
            {
                const auto& c = l.captures()[size_t (i)];
                m.name = c.name;
                size_t bytes = 0;
                for (auto& x : c.messages)
                    bytes += x.size();
                text = utf (core.spec (c.device).name) + ", " + String (int (c.messages.size())) + " messages, " +
                       String (int (bytes)) + " bytes";
            }
            else if (auto* x = i >= 0 && tab == pluginPresets ? p.editMeta (i) : nullptr)
                m = *x;
            else if (i >= 0 && tab <= bigskySlots)
                m = l.slot (device(), i).meta;
            if (i >= 0 && tab <= bigskySlots)
            {
                const auto& s = l.slot (device(), i);
                const int mc = core.spec (device()).machineByName (s.machine);
                text << "Slot " << utf (core.spec (device()).slotName (i))
                     << "\nMachine: " << (mc >= 0 ? utf (core.spec (device()).machines[size_t (mc)].name) : String ("not known"))
                     << "\nLocal values: "
                     << (s.snapshot.empty()
                             ? String ("none")
                             : String (int (s.snapshot.size())) +
                                   (s.snapshotConfirmed ? ", all reported by the pedal" : ", not confirmed by the pedal"))
                     << "\n\nNames cannot be read from the pedal over documented MIDI, so they are yours to fill in.";
            }
            StringArray t;
            for (auto& x : m.tags)
                t.add (utf (x));
            name.setText (utf (m.name), false);
            category.setText (utf (m.category), false);
            tags.setText (t.joinIntoString (", "), false);
            notes.setText (utf (m.notes), false);
            favourite.setToggleState (m.favourite, dontSendNotification);
            return 0;
        });
    if (tab == dumps && i < 0)
        text = "Press Record dump, then start the transfer on the pedal: GLOBLS > PR DMP. The bytes are stored exactly as "
               "received and are not decoded, because the format is not published.";
    info->setText (text, dontSendNotification);
    for (Component* c : std::initializer_list<Component*>{ &name, &category, &tags, &notes, &favourite, load, overwrite,
                                                           duplicate, remove, exportB, replay })
        c->setEnabled (i >= 0);
}

void LibraryPage::storeEditor()
{
    if (loading || item() < 0)
        return;
    const int i = item();
    core.withLibrary (
        [&] (PresetManager& p, PresetLibrarian& l)
        {
            if (tab == dumps)
            {
                l.captures()[size_t (i)].name = name.getText().toStdString();
                return 0;
            }
            if (auto* m = meta (p, l))
            {
                m->name = name.getText().toStdString();
                m->category = category.getText().toStdString();
                m->notes = notes.getText().toStdString();
                m->favourite = favourite.getToggleState();
                m->tags.clear();
                StringArray t;
                t.addTokens (tags.getText(), ",", "");
                t.trim();
                t.removeEmptyStrings();
                for (auto& x : t)
                    m->tags.push_back (x.toStdString());
            }
            return 0;
        });
    core.touchLibrary();
    revision = core.libraryRevision();
    list.repaint();
}

void LibraryPage::activate()
{
    const int i = item();
    if (i < 0)
        return;
    if (tab <= bigskySlots)
        core.selectPreset (device(), i);
    else if (tab == pluginPresets)
        core.loadPreset (i);
}

void LibraryPage::selectedRowsChanged (int)
{
    if (! loading)
        loadEditor();
}

void LibraryPage::listBoxItemDoubleClicked (int, const MouseEvent&) { activate(); }

void LibraryPage::paintListBoxItem (int row, Graphics& g, int w, int h, bool sel)
{
    if (! isPositiveAndBelow (row, int (items.size())))
        return;
    const int i = items[size_t (row)];
    if (sel)
        g.fillAll (col::panelHi);
    String left, main, right;
    bool fav = false;
    core.withLibrary (
        [&] (PresetManager& p, PresetLibrarian& l)
        {
            if (tab <= bigskySlots)
            {
                const auto& s = l.slot (device(), i);
                left = utf (core.spec (device()).slotName (i));
                main = utf (s.meta.name);
                right = utf (s.meta.category);
                fav = s.meta.favourite;
            }
            else if (tab == pluginPresets)
            {
                if (auto* x = p.find (i))
                {
                    main = utf (x->meta.name);
                    right = utf (x->meta.category);
                    fav = x->meta.favourite;
                }
            }
            else if (size_t (i) < l.captures().size())
                main = utf (l.captures()[size_t (i)].name);
            return 0;
        });
    const bool active = tab <= bigskySlots && state.device[index (device())].slot == i;
    Rectangle<int> r (12, 0, w - 24, h);
    if (left.isNotEmpty())
    {
        g.setColour (active ? deviceColour (device()) : col::dim);
        g.setFont (font (14, true));
        g.drawText (left, r.removeFromLeft (52), Justification::centredLeft);
    }
    if (fav)
    {
        Path star;
        star.addStar ({ float (r.getRight() - 8), float (h) / 2 }, 5, 3.0f, 7.0f);
        g.setColour (col::pending);
        g.fillPath (star);
    }
    r.removeFromRight (22);
    g.setFont (font (13));
    g.setColour (col::dim);
    g.drawText (right, r.removeFromRight (120), Justification::centredRight);
    g.setColour (main.isEmpty() ? col::unknown : col::text);
    g.setFont (font (14));
    g.drawText (main.isEmpty() ? String ("unnamed") : main, r, Justification::centredLeft);
}

void LibraryPage::refresh (const UiState& s)
{
    const bool slotChanged = s.device[index (device())].slot != state.device[index (device())].slot;
    state = s;
    if (core.libraryRevision() != revision)
        reload();
    else if (slotChanged)
        list.repaint();
    snapshot->setEnabled (tab <= bigskySlots && s.device[index (device())].slot == item() && item() >= 0);
    record->setButtonText (s.sysexRecording ? "Finish (" + String (int (s.sysexArmed)) + " received)" : "Record dump");
    record->setToggleState (s.sysexRecording, dontSendNotification);
}

void LibraryPage::resized()
{
    auto r = getLocalBounds();
    auto t = r.removeFromTop (34);
    const int w = t.getWidth() / 4;
    for (auto* b : tabs)
        b->setBounds (t.removeFromLeft (w).reduced (2, 0));
    r.removeFromTop (8);
    side = r.removeFromRight (360);
    r.removeFromRight (10);
    auto f = r.removeFromTop (32);
    if (onlyNamed.isVisible())
        onlyNamed.setBounds (f.removeFromRight (130));
    onlyFavourites.setBounds (f.removeFromRight (125));
    search.setBounds (f.withTrimmedRight (10));
    r.removeFromTop (8);
    auto foot = r.removeFromBottom (32);
    backup->setBounds (foot.removeFromLeft (150));
    foot.removeFromLeft (6);
    restore->setBounds (foot.removeFromLeft (110));
    r.removeFromBottom (8);
    list.setBounds (r);
    auto s = side.reduced (14).withTrimmedTop (24);
    name.setBounds (s.removeFromTop (32));
    s.removeFromTop (6);
    if (tab != dumps)
    {
        category.setBounds (s.removeFromTop (32));
        s.removeFromTop (6);
        tags.setBounds (s.removeFromTop (32));
        s.removeFromTop (6);
        notes.setBounds (s.removeFromTop (90));
        s.removeFromTop (6);
        favourite.setBounds (s.removeFromTop (28));
        s.removeFromTop (8);
    }
    const auto pair = [&s] (Component* a, Component* b)
    {
        auto q = s.removeFromTop (34);
        if (b)
        {
            a->setBounds (q.removeFromLeft (q.getWidth() / 2).withTrimmedRight (3));
            b->setBounds (q.withTrimmedLeft (3));
        }
        else
            a->setBounds (q);
        s.removeFromTop (6);
    };
    if (tab <= bigskySlots)
    {
        pair (load, nullptr);
        pair (snapshot, nullptr);
    }
    else if (tab == pluginPresets)
    {
        pair (save, nullptr);
        pair (load, overwrite);
        pair (duplicate, remove);
        pair (exportB, importB);
    }
    else
    {
        pair (record, nullptr);
        pair (replay, nullptr);
        pair (exportB, remove);
    }
    s.removeFromTop (6);
    info->setBounds (s.removeFromTop (jmin (170, s.getHeight())));
}

void LibraryPage::paint (Graphics& g) { drawPanel (g, side, "DETAILS"); }
} // namespace ui
