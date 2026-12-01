/*
 * Copyright 2021 Ingemar Hedvall
 * SPDX-License-Identifier: MIT
 */
#include <wx/docmdi.h>
#include "mdfview.h"
#include "mdfviewer.h"
#include "childframe.h"
#include "mainframe.h"

namespace mdf::viewer {

wxIMPLEMENT_DYNAMIC_CLASS(MdfView,wxView) //NOLINT

MdfDocument *MdfView::GetDoc() const {
  return dynamic_cast<MdfDocument*>(GetDocument());
}

ChildFrame* MdfView::GetChildFrame() const {
  return dynamic_cast<ChildFrame*>(GetFrame());
}

void MdfView::OnDraw(wxDC*) {
}

bool MdfView::OnCreate(wxDocument *doc, long flags) {
  if (doc == nullptr || !wxView::OnCreate( doc,flags)) {
    return false;
  }
  const MdfDocument* my_doc = GetDoc();
  if (my_doc == nullptr) {
    return false;
  }

  const auto& app = wxGetApp();
  if (auto* parent = dynamic_cast<MainFrame*>(app.GetTopWindow());
    parent != nullptr) {
    auto* frame = new ChildFrame(doc, this, parent,wxID_ANY,"MDF File");

    frame->Show();
    frame->Update();
    SetFrame(frame);

    switch (my_doc->GetNofDocs()) {
      case 0:
      case 1:
        frame->Maximize(true);
        break;

      case 2:
        parent->Tile(wxHORIZONTAL);
        break;

      default:
        parent->Cascade();
        break;
    }
  }

  return true;
}

bool MdfView::OnClose(bool del) {
  return wxView::OnClose(del);
}
void MdfView::OnUpdate(wxView *sender, wxObject *hint) {
  wxView::OnUpdate(sender, hint);
  auto* frame = GetFrame();
  const MdfDocument* doc = GetDoc();
  if (frame != nullptr && doc != nullptr) {
    const wxString title = doc->GetConfiguration().GetName();
    frame->Update();
    frame->SetLabel(title);
  }
}


}  // namespace mdf::viewer