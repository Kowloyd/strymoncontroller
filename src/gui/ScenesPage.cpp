#include "Pages.h"

namespace ui
{
using namespace juce;
using namespace sdc;
static constexpr uint32 swatches[]{ 0xff4fb3a5, 0xffe0a458, 0xff5fb8d9, 0xffd97b8e, 0xffa58be0, 0xff8fbf5f, 0xffb0b6bd };
static constexpr const char* swatchNames[]{ "Teal", "Amber", "Blue", "Rose", "Violet", "Green", "Grey" };

ScenesPage::ScenesPage (DualControlProcessor& p) : Page (p)
{
    styleEditor (name, "Scene name");
    styleEditor (category, "Category");
    styleEditor (description, "Description");
    styleEditor (filter, "Search scenes");
    description.setMultiLine (true);
    for (auto* e : { &name, &category, &description, &filter })
        addAndMakeVisible (e);
    const auto commit = [this]
    {
        core.editScene (selected,
                        [this] (Scene& s)
                        {
                            s.name = name.getText().toStdString();
                            s.category = category.getText().toStdString();
                            s.description = description.getText().toStdString();
                        });
        reload();
    };
    for (auto* e : { &name, &category, &description })
    {
        e->onFocusLost = commit;
        e->onReturnKey = commit;
    }
    filter.onTextChange = [this]
    {
        repaint();
    };
    addAndMakeVisible (routing);
    routing.onClick = [this]
    {
        core.editScene (selected, [this] (Scene& s) { s.recallRouting = routing.getToggleState(); });
        reload();
    };
    for (int i = 0; i < 7; ++i)
        colour.addItem (swatchNames[i], i + 1);
    addAndMakeVisible (colour);
    colour.onChange = [this]
    {
        if (const int i = colour.getSelectedId(); i > 0)
        {
            core.editScene (selected, [i] (Scene& s) { s.colour = swatches[i - 1]; });
            reload();
        }
    };
    recall = &button ("Recall", [this] { core.recallScene (selected); });
    recall->setColour (TextButton::buttonColourId, col::accent.darker (0.6f));
    store = &button ("Store current state here",
                     [this]
                     {
                         const auto go = [this]
                         {
                             core.storeScene (selected, name.getText().isEmpty() ? "Scene " + std::to_string (selected + 1)
                                                                                 : name.getText().toStdString());
                             reload();
                             select (selected);
                         };
                         if (scenes[size_t (selected)])
                             confirm (*this, "Replace scene " + String (selected + 1) + "?",
                                      "The stored contents of this scene will be replaced.", "Replace", go);
                         else
                             go();
                     });
    copy = &button ("Copy", [this] { copySource = selected; });
    paste = &button ("Paste",
                     [this]
                     {
                         const auto go = [this]
                         {
                             core.copyScene (copySource, selected);
                             reload();
                             select (selected);
                         };
                         if (scenes[size_t (selected)])
                             confirm (*this, "Replace scene " + String (selected + 1) + "?", "The copied scene will replace it.",
                                      "Replace", go);
                         else
                             go();
                     });
    clear = &button ("Delete",
                     [this]
                     {
                         confirm (*this, "Delete scene " + String (selected + 1) + "?", "This cannot be undone.", "Delete",
                                  [this]
                                  {
                                      core.clearScene (selected);
                                      reload();
                                      select (selected);
                                  });
                     });
    exportB = &button ("Export all",
                       [this]
                       {
                           const auto t = StateManager::wrap ("scenes", core.exportScenes());
                           saveTextFile (chooser, "Export scenes", "scenes.sdcscenes", { t.data(), t.size() });
                       });
    importB = &button ("Import all",
                       [this]
                       {
                           openTextFile (chooser, "Import scenes", "*.sdcscenes;*.json",
                                         [safe = SafePointer (this)] (std::string t)
                                         {
                                             if (! safe)
                                                 return;
                                             std::string e;
                                             if (auto j = StateManager::unwrap ("scenes", t, e))
                                                 confirm (*safe, "Replace all scenes?",
                                                          "The imported file replaces all 128 scenes.", "Replace",
                                                          [safe, j = *j]
                                                          {
                                                              if (safe)
                                                              {
                                                                  safe->core.importScenes (j);
                                                                  safe->reload();
                                                                  safe->select (0);
                                                              }
                                                          });
                                             else
                                                 notify (*safe, "Not imported", utf (e));
                                         });
                       });
    info = &label ("", 13);
    info->setJustificationType (Justification::topLeft);
    reload();
    select (0);
}

void ScenesPage::reload()
{
    scenes = core.scenes();
    repaint();
}

void ScenesPage::select (int i)
{
    selected = i;
    const auto& s = scenes[size_t (i)];
    const bool has = s.has_value();
    name.setText (has ? utf (s->name) : String(), dontSendNotification);
    category.setText (has ? utf (s->category) : String(), dontSendNotification);
    description.setText (has ? utf (s->description) : String(), dontSendNotification);
    routing.setToggleState (has && s->recallRouting, dontSendNotification);
    int c = 0;
    if (has)
        for (int k = 0; k < 7; ++k)
            if (swatches[k] == s->colour)
                c = k + 1;
    colour.setSelectedId (c, dontSendNotification);
    for (Component* x : std::initializer_list<Component*>{ &category, &description, &routing, &colour, recall, copy, clear })
        x->setEnabled (has);
    String t;
    if (has)
        for (auto d : allDevices)
        {
            const auto n = index (d);
            const auto& sp = core.spec (d);
            t << utf (sp.name) << ":  "
              << (s->state.presets[n] ? "preset " + utf (sp.slotName (*s->state.presets[n])) : String ("no preset change"))
              << ",  " << int (s->state.params[n].size()) << " parameters\n";
        }
    else
        t = "Empty. Storing keeps the presets, all known parameter values, macros, morph, clock and routing.";
    info->setText (t, dontSendNotification);
    repaint();
}

Rectangle<int> ScenesPage::cell (int i) const
{
    const int w = grid.getWidth() / 8, h = grid.getHeight() / 16;
    return Rectangle<int> (grid.getX() + i % 8 * w, grid.getY() + i / 8 * h, w, h).reduced (2);
}

int ScenesPage::cellAt (Point<int> p) const
{
    for (int i = 0; i < SceneManager::numScenes; ++i)
        if (cell (i).contains (p))
            return i;
    return -1;
}

void ScenesPage::mouseDown (const MouseEvent& e)
{
    if (const int i = cellAt (e.getPosition()); i >= 0)
    {
        reload();
        select (i);
    }
}

void ScenesPage::mouseDoubleClick (const MouseEvent& e)
{
    if (const int i = cellAt (e.getPosition()); i >= 0)
        core.recallScene (i);
}

void ScenesPage::refresh (const UiState& s)
{
    if (s.activeScene != active)
    {
        active = s.activeScene;
        repaint();
    }
    if (++ticks % 30 == 0 && ! name.hasKeyboardFocus (true))
        reload();
    paste->setEnabled (copySource >= 0 && copySource != selected);
}

void ScenesPage::resized()
{
    auto r = getLocalBounds();
    side = r.removeFromRight (300);
    r.removeFromRight (10);
    filter.setBounds (r.removeFromTop (32));
    r.removeFromTop (8);
    grid = r;
    auto s = side.reduced (14).withTrimmedTop (24);
    name.setBounds (s.removeFromTop (32));
    s.removeFromTop (6);
    auto row = s.removeFromTop (32);
    colour.setBounds (row.removeFromRight (90));
    row.removeFromRight (6);
    category.setBounds (row);
    s.removeFromTop (6);
    description.setBounds (s.removeFromTop (80));
    s.removeFromTop (6);
    routing.setBounds (s.removeFromTop (28));
    s.removeFromTop (8);
    recall->setBounds (s.removeFromTop (40));
    s.removeFromTop (6);
    store->setBounds (s.removeFromTop (34));
    s.removeFromTop (6);
    row = s.removeFromTop (32);
    const int w = row.getWidth() / 3;
    copy->setBounds (row.removeFromLeft (w).withTrimmedRight (4));
    paste->setBounds (row.removeFromLeft (w).withTrimmedRight (4));
    clear->setBounds (row);
    s.removeFromTop (12);
    info->setBounds (s.removeFromTop (96));
    row = side.reduced (14).removeFromBottom (32);
    exportB->setBounds (row.removeFromLeft (row.getWidth() / 2).withTrimmedRight (4));
    importB->setBounds (row);
}

void ScenesPage::paint (Graphics& g)
{
    drawPanel (g, side, "SCENE " + String (selected + 1));
    const auto f = filter.getText().trim();
    for (int i = 0; i < SceneManager::numScenes; ++i)
    {
        const auto r = cell (i).toFloat();
        const auto& s = scenes[size_t (i)];
        const bool hit =
            f.isEmpty() || (s && (utf (s->name) + " " + utf (s->category) + " " + utf (s->description)).containsIgnoreCase (f));
        g.setOpacity (hit ? 1.0f : 0.25f);
        g.setColour ((s ? col::panelHi : col::panel).withMultipliedAlpha (hit ? 1.0f : 0.3f));
        g.fillRoundedRectangle (r, 5);
        if (s)
        {
            g.setColour (Colour (s->colour).withMultipliedAlpha (hit ? 1.0f : 0.3f));
            g.fillRoundedRectangle (r.withWidth (5), 2);
        }
        if (i == active || i == selected)
        {
            g.setColour (i == active ? col::synced : col::text);
            g.drawRoundedRectangle (r.reduced (0.5f), 5, i == active ? 2.0f : 1.0f);
        }
        g.setColour (col::dim.withMultipliedAlpha (hit ? 1.0f : 0.3f));
        g.setFont (font (11));
        g.drawText (String (i + 1), r.reduced (10, 2).removeFromLeft (24), Justification::centredLeft);
        if (s)
        {
            g.setColour (col::text.withMultipliedAlpha (hit ? 1.0f : 0.3f));
            g.setFont (font (13));
            g.drawFittedText (utf (s->name), r.reduced (4, 2).withTrimmedLeft (30).toNearestInt(), Justification::centredLeft, 1);
        }
    }
}
} // namespace ui
