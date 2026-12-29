/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 TheSuperHackers
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// TheSuperHackers @feature W3DView material viewer window.
// Modeless frame with its own File menu: left pane is a native WW3D preview of
// a .w3d file, right pane is a read-only Qt panel replicating the 3ds Max W3D
// material editor. The panel is fed from the raw chunk data (W3dMaterialParser)
// while the preview uses the shared asset manager.

#pragma once

#include <string>
#include <vector>

#include "WWMath/vector3.h"
#include "WWMath/quat.h"
#include "WWMath/matrix3d.h"
#include "W3dMaterialData.h"
#include "../AnimationBar.h"

class CMaterialPreviewPane;

// TheSuperHackers @feature Several .w3d files open at once, one tab per file.
// The preview pane and the Qt panel are shared between tabs; this struct holds
// everything that is per-file. Only the ACTIVE tab can be dirty: switching away
// from unsaved edits prompts Save/Discard/Cancel first (the panel's edit
// session — undo stack included — cannot survive a document swap).
struct MaterialViewerTab
{
	std::string							sourceFilePath;		// disk path (title / reload); may be empty
	W3dMaterialViewer::MaterialDocument	document;			// parsed material chunks
	W3dMaterialViewer::MaterialDocument	livePreviewDoc;		// latest in-flight edits (active tab only)
	std::string							previewSignature;	// meshes, passes and stages of the loaded assets
	std::vector<std::string>			previewMeshNames;	// meshes of the loaded assets, under the names they were loaded with
	std::string							previewFailedSignature;	// the edit the preview could not build, so it is not retried
	bool								dirty = false;

	std::string							topLevelName;		// HLod / top render obj
	std::vector<std::string>			selectedMeshes;		// the first one fills the panel page
	bool								showFullObject = false;

	// Saved orbit camera so switching back to this tab restores its exact view.
	bool								cameraValid = false;
	Matrix3D							cameraTransform = Matrix3D(1);
	Vector3								cameraCenter = Vector3(0, 0, 0);
	Quaternion							cameraRotation = Quaternion(true);
	float								cameraDistance = 0.0f;
	float								cameraMinZoomAdjust = 0.0f;
};

class CMaterialViewerFrame : public CFrameWnd, private AnimationSource
{
public:
	CMaterialViewerFrame();
	virtual ~CMaterialViewerFrame();

	// Creates the window if needed and brings it to the foreground.
	static void ShowViewer();

	// Opens the viewer directly on an already-loaded asset (e.g. from the tree's
	// right-click menu). `objName` is the render-obj name to preview; `sourceFile`
	// is the .w3d filename from the asset source-file map (resolved through the
	// file factory) and may be empty. `meshName` optionally pre-selects a mesh
	// in the material panel.
	static void ShowViewerForAsset(const char *objName, const char *sourceFile, const char *meshName = nullptr);

	// Renders the preview pane of the open viewer (no-op when closed). Called
	// once per frame from CGraphicView::RepaintView, after the main render.
	static void RenderActivePreview();

	// True while a viewer with a Qt panel is open (drives idle-time Qt pumping).
	static bool HasQtPanel();

	// The viewer is an owned popup, so the main frame's theme broadcast (which
	// only walks descendants) misses it. Called explicitly on theme switches.
	static void NotifyThemeChanged();

protected:
	virtual void PostNcDestroy();

	// Keyboard input to the Qt panel (text fields, spin boxes) must bypass the
	// frame's accelerator table and MFC dialog-key handling, or editing keys
	// (Delete, Home/End, arrows, Ctrl+A, ...) get swallowed before Qt sees them.
	virtual BOOL PreTranslateMessage(MSG *msg);

	afx_msg int OnCreate(LPCREATESTRUCT create_struct);
	afx_msg void OnClose();
	afx_msg void OnDestroy();
	afx_msg void OnSize(UINT type, int cx, int cy);
	afx_msg BOOL OnEraseBkgnd(CDC *dc);
	afx_msg void OnTimer(UINT_PTR event_id);
	afx_msg void OnFileOpen();
	afx_msg void OnFileClose();
	afx_msg void OnFileSave();
	afx_msg void OnUpdateFileSave(CCmdUI *cmd_ui);
	afx_msg void OnToggleBackup();
	afx_msg void OnUpdateToggleBackup(CCmdUI *cmd_ui);
	afx_msg void OnEditUndo();
	afx_msg void OnUpdateEditUndo(CCmdUI *cmd_ui);
	afx_msg void OnEditRedo();
	afx_msg void OnUpdateEditRedo(CCmdUI *cmd_ui);
	afx_msg void OnEditRevert();
	afx_msg void OnUpdateEditRevert(CCmdUI *cmd_ui);
	afx_msg void OnBatchEdit();
	afx_msg void OnUpdateBatchEdit(CCmdUI *cmd_ui);
	afx_msg void OnBatchSelect();
	afx_msg void OnUpdateBatchSelect(CCmdUI *cmd_ui);
	afx_msg void OnShowFullObject();
	afx_msg void OnUpdateShowFullObject(CCmdUI *cmd_ui);
	afx_msg void OnTintSelection();
	afx_msg void OnUpdateTintSelection(CCmdUI *cmd_ui);
	afx_msg void OnBoneMode();
	afx_msg void OnBoneModeNext();
	afx_msg void OnUpdateBoneMode(CCmdUI *cmd_ui);
	afx_msg void OnBoneLook(UINT id);
	afx_msg void OnUpdateBoneLook(CCmdUI *cmd_ui);
	afx_msg void OnToggleAlpha();
	afx_msg void OnUpdateToggleAlpha(CCmdUI *cmd_ui);
	afx_msg void OnShaderAdditive();
	afx_msg void OnUpdateShaderAdditive(CCmdUI *cmd_ui);
	afx_msg void OnShaderAlphaTest();
	afx_msg void OnUpdateShaderAlphaTest(CCmdUI *cmd_ui);
	afx_msg void OnShaderAlphaBlend();
	afx_msg void OnUpdateShaderAlphaBlend(CCmdUI *cmd_ui);
	afx_msg void OnShaderAlphaBlendTest();
	afx_msg void OnUpdateShaderAlphaBlendTest(CCmdUI *cmd_ui);
	afx_msg void OnShaderDoubleSided();
	afx_msg void OnUpdateShaderDoubleSided(CCmdUI *cmd_ui);
	afx_msg void OnShaderBackfaceTint();
	afx_msg void OnUpdateShaderBackfaceTint(CCmdUI *cmd_ui);
	afx_msg void OnShaderBackfaceTintColor();
	afx_msg void OnLightFreeRoam();
	afx_msg void OnUpdateLightFreeRoam(CCmdUI *cmd_ui);
	afx_msg void OnLightPerFace();
	afx_msg void OnUpdateLightPerFace(CCmdUI *cmd_ui);
	afx_msg void OnShowGround();
	afx_msg void OnUpdateShowGround(CCmdUI *cmd_ui);
	afx_msg void OnGroundReset();
	afx_msg void OnUpdateGroundReset(CCmdUI *cmd_ui);
	afx_msg void OnDropFiles(HDROP drop);
	afx_msg LRESULT OnPartPicked(WPARAM wparam, LPARAM lparam);
	afx_msg LRESULT OnThemeChanged(WPARAM wparam, LPARAM lparam);
	DECLARE_MESSAGE_MAP()

	// Fired by the Qt tab bar for user interaction (never for programmatic
	// updates). The thunks PostMessage the request to the frame and return, so
	// the heavy work (dirty prompt, asset reload, tab-bar rebuild) never runs
	// inside QTabBar's own mouse-event stack.
	afx_msg LRESULT OnTabAction(WPARAM wparam, LPARAM lparam);
	void OnTabChanged(int index);
	void OnTabCloseRequested(int index);
	static void TabChangedThunk(int index);
	static void TabCloseRequestedThunk(int index);

private:
	void Layout(int cx, int cy);
	void ReassertLayout();
	void ApplyPanelTheme();

	// The shader toggles of the main toolbar, with the same commands and icons
	void CreateToolBar();
	void ApplyToolBarTheme();
	void UpdatePreviewModel();

	// Positions the ground-height slider thumb from the pane's current ground Z
	// (called when the toggle turns on and after every model change, which
	// re-derives the slider's range from the new bounding box).
	void SyncGroundSlider();

	// Qt ground-slider value change (user drag); maps position onto the pane's
	// height range. The thunk is handed to the Qt bridge.
	void OnGroundSliderChanged(int pos);
	static void GroundSliderChangedThunk(int pos);
	void OnPanelMeshesSelected(const char *const *meshNames, int count);
	static void PanelMeshesSelectedThunk(const char *const *meshNames, int count);

	// Batch Select: copy the active tab's mesh selection (matched by sub-object
	// name, container ignored) into every other tab's remembered selection.
	void SyncSelectedMeshesAcrossTabs();

	//----- Animation bar -------------------------------------------------------

	// Re-lists the animations that target the previewed object's hierarchy
	// (HAnimClass::Get_HName matched against the object's HTree name) and
	// shows/hides the bar. Skips the rebuild when the list is unchanged so a
	// mesh click during playback doesn't restart the animation.
	void RefreshAnimBar();

	// Animations and bones belong to the whole object, so using them leaves the mesh view
	void ShowWholeObject();

	// AnimationSource, for the bar
	virtual bool Get_State(State &state) override;
	virtual void List_Animations(std::vector<CString> &names) override;
	virtual void Choose_Animation(const CString &name) override;
	virtual void Go_To_Frame(int frame) override;
	virtual void Step(int frames) override;
	virtual void Play(bool play) override;
	virtual void Set_Looping(bool looping) override;
	virtual void Set_Speed(float speed) override;
	virtual void Focus_View() override;
	virtual bool Needs_Animation_List() const override { return true; }

	// Edit-mode host hooks handed to the Qt panel (see MaterialPanel.h).
	bool RunEditGate();
	bool SaveDocument(const W3dMaterialViewer::MaterialDocument &document);

	// Batch edit: after the active file is saved, propagate ONLY the fields the
	// user actually changed (diffed as `baseline` vs `edited`) to every OTHER
	// open tab's file. Meshes are matched across files by their sub-object name
	// (the part after the last '.'), so a unit's state variants (AVCOMMAND.TURRET,
	// AVCOMMAND_D.TURRET, ...) all receive the change while keeping each file's own
	// textures, colours, and unedited settings. Returns the number of meshes
	// changed across all other files; sets `filesTouched`.
	int BatchPropagate(const W3dMaterialViewer::MaterialDocument &baseline,
		const W3dMaterialViewer::MaterialDocument &edited, int &filesTouched);

	void RevertDocument();
	void OnPanelDirtyChanged(bool dirty);
	static bool EditGateThunk();
	static bool SaveThunk(const W3dMaterialViewer::MaterialDocument &document);
	static void RevertThunk();
	static void DirtyChangedThunk(bool dirty);
	static void ResolveTextureThunk(W3dMaterialViewer::TextureData &texture);

	// Live-preview: the panel calls this after every committed edit. We copy the
	// document and (re)start a short debounce timer; when it fires the edited
	// materials are stamped onto the live preview render object in memory (no
	// file write). See MaterialPreviewPane::ApplyLiveMaterials.
	void OnPanelLivePreview(const W3dMaterialViewer::MaterialDocument &document);
	static void LivePreviewThunk(const W3dMaterialViewer::MaterialDocument &document);

	// Reloads this file's assets so the preview reflects freshly saved bytes.
	void ReloadAssetsForPreview();
	bool LoadEditedAssetsForPreview();
	void RemovePreviewPrototypes();

	// Save / Discard / Cancel prompt used before the document is replaced;
	// returns false only when the user cancels.
	bool PromptSaveIfDirty();

	void UpdateTitle();

	//----- Tabs ----------------------------------------------------------------

	// Active-tab accessor. Returns a shared scratch tab when none is open so the
	// panel callbacks (which can fire before the first file loads or after the
	// last one closes) never index out of range — the scratch state is simply
	// thrown away. Guard real work with HasTabs().
	MaterialViewerTab &Active();
	bool HasTabs() const { return !m_Tabs.empty(); }

	// Opens `path` as a new tab, or switches to its tab if already open. Prompts
	// for unsaved edits before leaving the current tab; returns false if the
	// user cancelled or the file could not be parsed. `meshName` optionally
	// pre-selects a mesh in the panel.
	bool OpenFileInTab(const char *path, const char *meshName = nullptr);

	// Tab-opening back end shared with ShowViewerForAsset (which may have no
	// on-disk file). Appends `tab` and activates it.
	void AppendTabAndActivate(MaterialViewerTab &tab);

	// Makes `index` active: snapshots the outgoing tab's camera, reloads the
	// incoming file's assets (files can contain identically-named prototypes,
	// so the shared asset manager must hold THIS file's versions), feeds the
	// panel and restores mesh selection + camera. Does NOT prompt for unsaved
	// edits — callers do.
	void ActivateTab(int index);

	// Captures the preview camera into the active tab before a switch.
	void SnapshotActiveTab();

	// Closes tab `index` (prompting for unsaved edits when it is the active
	// one); closes the whole window when the last tab goes. Returns false if
	// the user cancelled.
	bool CloseTab(int index);

	// Mirrors m_Tabs into the Qt tab bar and relayouts (the strip shows only
	// when at least one tab is open).
	void RebuildTabBar();

	// Index of the tab already showing `path` (case-insensitive), or -1.
	int FindTab(const char *path) const;

	// Tab caption: file name (or top-level asset name) plus a dirty '*'.
	static std::string TabLabel(const MaterialViewerTab &tab);

	static CMaterialViewerFrame *_TheInstance;

	CToolBar				m_ToolBar;
	CImageList				m_ToolBarImagesLight;
	CImageList				m_ToolBarImagesDark;
	CMaterialPreviewPane	*m_Preview;
	CStatic					m_PlaceholderText;	// shown where the Qt panel would be
	HWND					m_PanelWnd;
	HWND					m_TabBarWnd;		// Qt QTabBar hosted in the frame
	HWND					m_GroundSliderWnd;	// Qt QSlider for ground height
	CAnimationBar			m_AnimBar;			// under the preview

	// Animations matching the previewed object's hierarchy (full asset names,
	// "HTREE.ANIM"); fills the bar's list. Empty = bar hidden.
	std::vector<CString>	m_AnimNames;
	bool					m_AnimBarVisible;

	std::vector<MaterialViewerTab>	m_Tabs;
	int						m_ActiveTab;		// index into m_Tabs, -1 when empty

	// True while a refresh timer is pending for the debounced live preview
	// (the pending document itself lives in the active tab).
	bool					m_LivePreviewPending;

	// Edit > Batch Edit: when on, saving the active file also applies the same
	// per-mesh edits to every other open tab's file (matched by sub-object name).
	bool					m_BatchEdit;

	// Edit > Batch Select: when on, selecting a mesh in the panel also selects
	// the same-sub-named mesh (container ignored) in every other tab, so
	// switching tabs stays on the same sub-object. Tabs without a match are left
	// on their own selection (silent).
	bool					m_BatchSelect;

	// True while ActivateTab is programmatically setting the panel document +
	// selection, so the mesh-selected callback it triggers is ignored (it would
	// otherwise clobber the tab's remembered mesh with the panel's default).
	bool					m_RestoringSelection;

	// Per-file outcome lines from the last BatchPropagate, shown in the summary
	// popup so a skipped/rejected file is explained rather than silently dropped.
	CString					m_BatchReport;
};
