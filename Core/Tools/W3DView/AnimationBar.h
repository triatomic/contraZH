/*
**	Command & Conquer Renegade(tm)
**	Copyright 2025 Electronic Arts Inc.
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

// Playback controls and frame ruler, docked under a 3D view while an animation is shown.

#pragma once

#include <vector>

class CGraphicView;

// The playback that an animation bar shows and controls
class AnimationSource
{
public:
	struct State
	{
		const char *	name;
		int				frame;
		int				last_frame;
		float				speed;
		bool				playing;
		bool				looping;
		bool				reversed;
	};

	virtual ~AnimationSource () {}

	// False while no animation is loaded
	virtual bool	Get_State (State &state) = 0;
	virtual void	List_Animations (std::vector<CString> &names) = 0;
	virtual void	Choose_Animation (const CString &name) = 0;

	// These two also pause
	virtual void	Go_To_Frame (int frame) = 0;
	virtual void	Step (int frames) = 0;

	virtual void	Play (bool play) = 0;
	virtual void	Set_Looping (bool looping) = 0;
	virtual void	Set_Reversed (bool reversed) = 0;
	virtual void	Set_Speed (float speed) = 0;

	// Takes the keyboard back from the bar's frame box
	virtual void	Focus_View () = 0;

	// Whether the bar holds the only list of animations, so that a narrow bar keeps it
	virtual bool	Needs_Animation_List () const = 0;
};

// The loaded animations of a skeleton, sorted by name
void Find_Animations (const char *skeleton_name, std::vector<CString> &names);

class CAnimationBar : public CWnd
{
public:
	enum { BAR_HEIGHT = 44 };

	CAnimationBar ();
	virtual ~CAnimationBar () override;

	BOOL	Create_Bar (CWnd *parent, AnimationSource *source);

	// Reads the playback state and repaints if any of it changed
	void	Sync ();

protected:
	virtual BOOL PreTranslateMessage (MSG *msg) override;

	afx_msg void OnPaint ();
	afx_msg BOOL OnEraseBkgnd (CDC *dc);
	afx_msg void OnSize (UINT type, int cx, int cy);
	afx_msg void OnMouseMove (UINT flags, CPoint point);
	afx_msg void OnLButtonDown (UINT flags, CPoint point);
	afx_msg void OnLButtonUp (UINT flags, CPoint point);
	afx_msg void OnCaptureChanged (CWnd *wnd);
	afx_msg LRESULT OnMouseLeave (WPARAM wparam, LPARAM lparam);
	afx_msg LRESULT OnThemeChanged (WPARAM wparam, LPARAM lparam);
	afx_msg HBRUSH OnCtlColor (CDC *dc, CWnd *wnd, UINT ctl_color);
	afx_msg void OnFrameEditKillFocus ();
	DECLARE_MESSAGE_MAP()

private:
	enum Part
	{
		PART_NONE = -1,
		PART_ANIMATION = 0,
		PART_FIRST,
		PART_BACK,
		PART_PLAY,
		PART_FORWARD,
		PART_LAST,
		PART_LOOP,
		PART_REVERSE,
		PART_SLIDER,
		PART_FRAME,
		PART_TOTAL,
		PART_SPEED,
		PART_COUNT
	};

	struct Palette;

	void	Layout ();
	Part	Hit_Test (CPoint point) const;
	void	Activate (Part part);
	void	Seek_To_Point (CPoint point);
	// Opens a list above the part. Returns the index of the choice, or -1.
	int	Choose_From_List (Part part, const std::vector<CString> &entries, int current);
	void	Choose_Animation ();
	void	Choose_Speed ();
	void	Begin_Frame_Edit ();
	void	End_Frame_Edit (bool commit);
	int	Frame_To_X (int frame) const;
	void	Draw_Shapes (CDC &dc, const Palette &colors) const;
	void	Draw_Texts (CDC &dc, const Palette &colors) const;

	AnimationSource *	m_Source;
	CRect		m_Rects[PART_COUNT];
	CEdit		m_FrameEdit;
	CFont		m_Font;
	CFont		m_SmallFont;
	CBrush	m_EditBrush;
	CToolTipCtrl	m_ToolTip;
	ULONG_PTR	m_GdiPlusToken;

	Part		m_Hot;
	Part		m_Pressed;
	bool		m_TrackingLeave;

	// What the bar shows
	CString	m_AnimationName;
	int		m_Frame;
	int		m_LastFrame;
	float		m_Speed;
	bool		m_Playing;
	bool		m_Looping;
	bool		m_Reversed;
};


// Holds the 3D view with the animation bar below it. It is the right pane of the splitter.
class CGraphicPane : public CWnd
{
	DECLARE_DYNCREATE(CGraphicPane)
public:
	CGraphicPane ();

	CWnd *			Get_View () const		{ return m_View; }
	CAnimationBar &	Get_Bar ()			{ return m_Bar; }
	void				Show_Bar (bool show);

protected:
	afx_msg int OnCreate (LPCREATESTRUCT create);
	afx_msg void OnSize (UINT type, int cx, int cy);
	afx_msg BOOL OnEraseBkgnd (CDC *dc);
	DECLARE_MESSAGE_MAP()

private:
	void	Layout ();

	CWnd *			m_View;
	CAnimationBar	m_Bar;
	bool				m_BarShown;
};


// The callers of GetPane (0, 1) want the 3D view, not the pane around it
class CViewSplitterWnd : public CSplitterWnd
{
public:
	CWnd *			GetPane (int row, int col) const;
	CGraphicPane *	Get_Graphic_Pane () const;
	virtual void	SetActivePane (int row, int col, CWnd *wnd = nullptr) override;
};
