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

#include "StdAfx.h"
#include "AnimationBar.h"
#include "resource.h"
#include "DataTreeView.h"
#include "GraphicView.h"
#include "MainFrm.h"
#include "Utils.h"
#include "W3DDarkMode.h"
#include "W3DViewDoc.h"
#include "WW3D2/assetmgr.h"
#include "WW3D2/hanim.h"
#include "WW3D2/htree.h"
#include "WW3D2/rendobj.h"

#include <algorithm>
#include <vector>
#include <objidl.h>

namespace Gdiplus
{
	using std::min;
	using std::max;
}
#include <gdiplus.h>
#pragma comment(lib, "gdiplus.lib")


namespace
{
	const char * const BAR_CLASS_NAME = "W3DViewAnimationBar";
	const UINT FRAME_EDIT_ID = 1;

	const float SPEEDS[] = { 0.1f, 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f };

	CString Speed_Text (float speed)
	{
		// Two decimals only when the speed needs them
		const int percent = (int)(speed * 100.0f + 0.5f);
		CString text;
		text.Format ((percent % 10 == 0) ? "%.1fx" : "%.2fx", percent / 100.0f);
		return text;
	}

	// The part after the skeleton name
	CString Short_Name (const CString &name)
	{
		const int dot = name.ReverseFind ('.');
		return (dot >= 0) ? name.Mid (dot + 1) : name;
	}

	Gdiplus::Color To_Color (COLORREF color)
	{
		return Gdiplus::Color (GetRValue (color), GetGValue (color), GetBValue (color));
	}

	void Fill_Rounded (Gdiplus::Graphics &graphics, const CRect &rect, float radius, COLORREF fill, COLORREF edge)
	{
		const float left = (float)rect.left;
		const float top = (float)rect.top;
		const float right = (float)rect.right - 1.0f;
		const float bottom = (float)rect.bottom - 1.0f;
		const float size = radius * 2.0f;

		Gdiplus::GraphicsPath path;
		path.AddArc (left, top, size, size, 180.0f, 90.0f);
		path.AddArc (right - size, top, size, size, 270.0f, 90.0f);
		path.AddArc (right - size, bottom - size, size, size, 0.0f, 90.0f);
		path.AddArc (left, bottom - size, size, size, 90.0f, 90.0f);
		path.CloseFigure ();

		Gdiplus::SolidBrush brush (To_Color (fill));
		Gdiplus::Pen pen (To_Color (edge));
		graphics.FillPath (&brush, &path);
		graphics.DrawPath (&pen, &path);
	}

	void Fill_Triangle (Gdiplus::Graphics &graphics, const Gdiplus::Brush &brush, float x0, float y0, float x1, float y1, float x2, float y2)
	{
		const Gdiplus::PointF points[3] = { Gdiplus::PointF (x0, y0), Gdiplus::PointF (x1, y1), Gdiplus::PointF (x2, y2) };
		graphics.FillPolygon (&brush, points, 3);
	}

	void Draw_Down_Arrow (Gdiplus::Graphics &graphics, const CRect &rect, COLORREF color)
	{
		Gdiplus::SolidBrush brush (To_Color (color));
		const float x = (float)rect.right - 11.0f;
		const float y = (float)rect.CenterPoint ().y;
		Fill_Triangle (graphics, brush, x - 4.0f, y - 2.0f, x + 4.0f, y - 2.0f, x, y + 3.0f);
	}
}


void
Find_Animations (const char *skeleton_name, std::vector<CString> &names)
{
	AssetIterator *iterator = WW3DAssetManager::Get_Instance ()->Create_HAnim_Iterator ();
	for (iterator->First (); !iterator->Is_Done (); iterator->Next ())
	{
		HAnimClass *animation = WW3DAssetManager::Get_Instance ()->Get_HAnim (iterator->Current_Item_Name ());
		if (animation != nullptr)
		{
			if (::lstrcmpi (animation->Get_HName (), skeleton_name) == 0)
			{
				names.push_back (animation->Get_Name ());
			}
			animation->Release_Ref ();
		}
	}
	delete iterator;
	std::sort (names.begin (), names.end ());
}


namespace
{
	// Playback of the main 3D view
	class MainAnimationSource : public AnimationSource
	{
	public:
		virtual bool Get_State (State &state) override
		{
			CW3DViewDoc *doc = ::GetCurrentDocument ();
			CGraphicView *view = ::Get_Graphic_View ();
			HAnimClass *animation = (doc != nullptr) ? doc->GetCurrentAnimation () : nullptr;
			if (animation == nullptr || view == nullptr)
			{
				return false;
			}
			state.name = animation->Get_Name ();
			state.frame = doc->GetCurrentFrame ();
			state.last_frame = animation->Get_Num_Frames () - 1;
			state.speed = view->GetAnimationSpeed ();
			state.playing = (view->GetAnimationState () == CGraphicView::AnimPlaying);
			state.looping = doc->Is_Animation_Looping ();
			state.reversed = doc->Is_Animation_Reversed ();
			return true;
		}

		virtual void List_Animations (std::vector<CString> &names) override
		{
			RenderObjClass *displayed = ::GetCurrentDocument ()->GetDisplayedObject ();
			const HTreeClass *skeleton = (displayed != nullptr) ? displayed->Get_HTree () : nullptr;
			if (skeleton != nullptr)
			{
				Find_Animations (skeleton->Get_Name (), names);
			}
		}

		virtual void Choose_Animation (const CString &name) override
		{
			// Through the tree when it lists the animation, so that its selection follows
			CDataTreeView *tree = (CDataTreeView *)Frame ()->GetPane (0, 0);
			if (!tree->Select_Animation (name))
			{
				::GetCurrentDocument ()->PlayAnimation (::GetCurrentDocument ()->GetDisplayedObject (), name, false, false);
			}
		}

		virtual void Go_To_Frame (int frame) override
		{
			Frame ()->Go_To_Animation_Frame (frame);
		}

		virtual void Step (int frames) override
		{
			Frame ()->SendMessage (WM_COMMAND, (frames < 0) ? IDM_ANI_STEP_BKWD : IDM_ANI_STEP_FWD);
		}

		virtual void Play (bool play) override
		{
			Frame ()->SendMessage (WM_COMMAND, play ? IDM_ANI_START : IDM_ANI_PAUSE);
		}

		virtual void Set_Looping (bool looping) override
		{
			::GetCurrentDocument ()->Set_Animation_Looping (looping);
		}

		virtual void Set_Reversed (bool reversed) override
		{
			::GetCurrentDocument ()->Set_Animation_Reversed (reversed);
		}

		virtual void Set_Speed (float speed) override
		{
			::Get_Graphic_View ()->SetAnimationSpeed (speed);
		}

		virtual void Focus_View () override
		{
			::Get_Graphic_View ()->SetFocus ();
		}

		virtual bool Needs_Animation_List () const override
		{
			return false;
		}

	private:
		static CMainFrame *Frame ()
		{
			return (CMainFrame *)::AfxGetMainWnd ();
		}
	};

	MainAnimationSource TheMainAnimation;
}


struct CAnimationBar::Palette
{
	COLORREF	back;
	COLORREF	edge;
	COLORREF	text;
	COLORREF	dim;
	COLORREF	hot;
	COLORREF	field;
	COLORREF	field_edge;
	COLORREF	track;
	COLORREF	accent;
	COLORREF	accent_hot;
	COLORREF	toggled;
	COLORREF	thumb;

	Palette ()
	{
		if (W3DDarkMode::IsDark ())
		{
			back = W3DDarkMode::GetDlgBackgroundColor ();
			edge = W3DDarkMode::GetEdgeColor ();
			text = W3DDarkMode::GetTextColor ();
			dim = W3DDarkMode::GetDarkerTextColor ();
			hot = W3DDarkMode::GetHotBackgroundColor ();
			field = W3DDarkMode::GetCtrlBackgroundColor ();
			field_edge = RGB (105, 105, 105);
			track = RGB (90, 90, 90);
			accent = RGB (76, 160, 255);
			accent_hot = RGB (110, 180, 255);
			toggled = RGB (38, 66, 98);
			thumb = RGB (235, 235, 235);
		}
		else
		{
			back = ::GetSysColor (COLOR_3DFACE);
			edge = ::GetSysColor (COLOR_3DSHADOW);
			text = ::GetSysColor (COLOR_BTNTEXT);
			dim = RGB (100, 100, 100);
			hot = RGB (218, 228, 240);
			field = ::GetSysColor (COLOR_WINDOW);
			field_edge = RGB (150, 150, 150);
			track = RGB (185, 185, 185);
			accent = RGB (0, 120, 215);
			accent_hot = RGB (40, 145, 235);
			toggled = RGB (204, 228, 247);
			thumb = RGB (255, 255, 255);
		}
	}
};


BEGIN_MESSAGE_MAP(CAnimationBar, CWnd)
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_SIZE()
	ON_WM_MOUSEMOVE()
	ON_WM_LBUTTONDOWN()
	ON_WM_LBUTTONUP()
	ON_WM_CAPTURECHANGED()
	ON_WM_CTLCOLOR()
	ON_MESSAGE(WM_MOUSELEAVE, OnMouseLeave)
	ON_MESSAGE(WM_W3DVIEW_THEME_CHANGED, OnThemeChanged)
	ON_EN_KILLFOCUS(FRAME_EDIT_ID, OnFrameEditKillFocus)
END_MESSAGE_MAP()


CAnimationBar::CAnimationBar ()
	: m_Source (nullptr),
	  m_GdiPlusToken (0),
	  m_Hot (PART_NONE),
	  m_Pressed (PART_NONE),
	  m_TrackingLeave (false),
	  m_Frame (0),
	  m_LastFrame (0),
	  m_Speed (1.0f),
	  m_Playing (false),
	  m_Looping (true),
	  m_Reversed (false)
{
	Gdiplus::GdiplusStartupInput input;
	Gdiplus::GdiplusStartup (&m_GdiPlusToken, &input, nullptr);
}


CAnimationBar::~CAnimationBar ()
{
	Gdiplus::GdiplusShutdown (m_GdiPlusToken);
}


BOOL
CAnimationBar::Create_Bar (CWnd *parent, AnimationSource *source)
{
	m_Source = source;

	// No CS_DBLCLKS, so that quick clicks on a step button all count. The name also keeps
	// the dark mode code from painting over the bar, as it does for the Afx classes.
	WNDCLASS window_class = { 0 };
	window_class.lpfnWndProc = ::DefWindowProc;
	window_class.hInstance = ::AfxGetInstanceHandle ();
	window_class.hCursor = ::LoadCursor (nullptr, IDC_ARROW);
	window_class.lpszClassName = BAR_CLASS_NAME;
	if (!::AfxRegisterClass (&window_class))
	{
		return FALSE;
	}

	if (!CreateEx (0, BAR_CLASS_NAME, "", WS_CHILD | WS_CLIPCHILDREN, CRect (0, 0, 0, 0), parent, 0))
	{
		return FALSE;
	}

	NONCLIENTMETRICS metrics = { sizeof (NONCLIENTMETRICS) };
	::SystemParametersInfo (SPI_GETNONCLIENTMETRICS, metrics.cbSize, &metrics, 0);
	m_Font.CreateFontIndirect (&metrics.lfMenuFont);
	metrics.lfMenuFont.lfHeight = -9;
	m_SmallFont.CreateFontIndirect (&metrics.lfMenuFont);

	m_FrameEdit.Create (WS_CHILD | ES_NUMBER | ES_CENTER, CRect (0, 0, 0, 0), this, FRAME_EDIT_ID);
	m_FrameEdit.SetFont (&m_Font);
	m_FrameEdit.SetLimitText (6);

	m_ToolTip.Create (this);
	static const struct { Part part; const char *text; } TIPS[] =
	{
		{ PART_ANIMATION, "Choose the animation" },
		{ PART_FIRST, "First frame" },
		{ PART_BACK, "One frame back" },
		{ PART_PLAY, "Play or pause" },
		{ PART_FORWARD, "One frame forward" },
		{ PART_LAST, "Last frame" },
		{ PART_LOOP, "Loop. When off, playback stops at the end" },
		{ PART_REVERSE, "Play backwards" },
		{ PART_FRAME, "Click to type a frame" },
		{ PART_SPEED, "Playback speed" },
	};
	for (int index = 0; index < ARRAY_SIZE (TIPS); index ++)
	{
		m_ToolTip.AddTool (this, TIPS[index].text, CRect (0, 0, 0, 0), TIPS[index].part + 1);
	}
	m_ToolTip.Activate (TRUE);
	return TRUE;
}


void
CAnimationBar::Sync ()
{
	AnimationSource::State state;
	if (m_Source == nullptr || !m_Source->Get_State (state))
	{
		return;
	}

	const int last_frame = std::max (0, state.last_frame);
	const int frame = std::min (std::max (0, state.frame), last_frame);
	if (m_AnimationName == state.name && m_Frame == frame && m_LastFrame == last_frame &&
		 m_Speed == state.speed && m_Playing == state.playing && m_Looping == state.looping && m_Reversed == state.reversed)
	{
		return;
	}

	m_AnimationName = state.name;
	m_Frame = frame;
	m_Speed = state.speed;
	m_Playing = state.playing;
	m_Looping = state.looping;
	m_Reversed = state.reversed;
	if (m_LastFrame != last_frame)
	{
		// The frame total takes more room for longer animations
		m_LastFrame = last_frame;
		Layout ();
	}

	// The render messages of the 3D view would hold WM_PAINT back
	Invalidate (FALSE);
	UpdateWindow ();
}


void
CAnimationBar::Layout ()
{
	for (int index = 0; index < PART_COUNT; index ++)
	{
		m_Rects[index].SetRectEmpty ();
	}
	if (m_ToolTip.m_hWnd == nullptr)
	{
		// Windows sends the first WM_SIZE before Create_Bar has made the child windows
		return;
	}

	CRect client;
	GetClientRect (&client);
	const int middle = client.CenterPoint ().y;

	// A narrow bar gives up the animation list and the speed first, then the frame number
	const bool keep_list = m_Source->Needs_Animation_List ();
	const bool show_animation = client.Width () >= (keep_list ? 536 : 666);
	const bool show_speed = client.Width () >= (keep_list ? 666 : 526);
	const bool show_frame = client.Width () >= 446;

	int left = client.left + 8;
	if (show_animation)
	{
		m_Rects[PART_ANIMATION].SetRect (left, middle - 11, left + 128, middle + 12);
		left += 136;
	}

	for (int part = PART_FIRST; part <= PART_REVERSE; part ++)
	{
		const int width = (part == PART_PLAY) ? 32 : 26;
		if (part == PART_LOOP)
		{
			left += 4;
		}
		m_Rects[part].SetRect (left, middle - 13, left + width, middle + 14);
		left += width;
	}

	int right = client.right - 8;
	if (show_speed)
	{
		m_Rects[PART_SPEED].SetRect (right - 62, middle - 11, right, middle + 12);
		right -= 70;
	}
	if (show_frame)
	{
		CClientDC dc (this);
		CFont *old_font = dc.SelectObject (&m_Font);
		CString total;
		total.Format ("/ %d", m_LastFrame);
		const int total_width = dc.GetTextExtent (total).cx + 4;
		dc.SelectObject (old_font);

		m_Rects[PART_TOTAL].SetRect (right - total_width, middle - 11, right, middle + 12);
		right -= total_width + 6;
		m_Rects[PART_FRAME].SetRect (right - 40, middle - 11, right, middle + 12);
		right -= 48;
	}

	// The thumb and the first and last number reach past the ends of the track
	if (right - left > 60)
	{
		m_Rects[PART_SLIDER].SetRect (left + 16, client.top + 4, right - 10, client.bottom);
	}

	for (int index = 0; index < PART_COUNT; index ++)
	{
		m_ToolTip.SetToolRect (this, index + 1, &m_Rects[index]);
	}
	if (m_FrameEdit.IsWindowVisible ())
	{
		End_Frame_Edit (false);
	}
}


CAnimationBar::Part
CAnimationBar::Hit_Test (CPoint point) const
{
	for (int index = 0; index < PART_COUNT; index ++)
	{
		CRect rect = m_Rects[index];
		if (index == PART_SLIDER && !rect.IsRectEmpty ())
		{
			rect.InflateRect (8, 0);
		}
		if (index != PART_TOTAL && rect.PtInRect (point))
		{
			return (Part)index;
		}
	}
	return PART_NONE;
}


int
CAnimationBar::Frame_To_X (int frame) const
{
	const CRect &rect = m_Rects[PART_SLIDER];
	return (m_LastFrame > 0) ? rect.left + ::MulDiv (rect.Width (), frame, m_LastFrame) : rect.left;
}


void
CAnimationBar::Draw_Shapes (CDC &dc, const Palette &colors) const
{
	Gdiplus::Graphics graphics (dc.m_hDC);
	graphics.SetSmoothingMode (Gdiplus::SmoothingModeAntiAlias);

	static const Part FIELDS[] = { PART_ANIMATION, PART_FRAME, PART_SPEED };
	for (int index = 0; index < ARRAY_SIZE (FIELDS); index ++)
	{
		const CRect &rect = m_Rects[FIELDS[index]];
		if (!rect.IsRectEmpty ())
		{
			Fill_Rounded (graphics, rect, 2.0f, colors.field, (m_Hot == FIELDS[index]) ? colors.accent : colors.field_edge);
			if (FIELDS[index] != PART_FRAME)
			{
				Draw_Down_Arrow (graphics, rect, colors.text);
			}
		}
	}

	for (int part = PART_FIRST; part <= PART_REVERSE; part ++)
	{
		const CRect &rect = m_Rects[part];
		const bool hot = (m_Hot == part) && (m_Pressed == PART_NONE || m_Pressed == part);
		COLORREF glyph_color = colors.text;
		if (part == PART_PLAY)
		{
			const COLORREF fill = hot ? colors.accent_hot : colors.accent;
			Fill_Rounded (graphics, rect, 4.0f, fill, fill);
			glyph_color = RGB (255, 255, 255);
		}
		else if ((part == PART_LOOP && m_Looping) || (part == PART_REVERSE && m_Reversed))
		{
			Fill_Rounded (graphics, rect, 3.0f, colors.toggled, colors.accent);
			glyph_color = colors.accent;
		}
		else if (hot)
		{
			Fill_Rounded (graphics, rect, 3.0f, colors.hot, colors.hot);
		}

		Gdiplus::SolidBrush brush (To_Color (glyph_color));
		const float x = rect.left + rect.Width () * 0.5f;
		const float y = rect.top + rect.Height () * 0.5f;
		switch (part)
		{
			case PART_FIRST:
				graphics.FillRectangle (&brush, x - 6.0f, y - 5.0f, 2.0f, 10.0f);
				Fill_Triangle (graphics, brush, x + 5.0f, y - 5.0f, x - 3.5f, y, x + 5.0f, y + 5.0f);
				break;
			case PART_LAST:
				graphics.FillRectangle (&brush, x + 4.0f, y - 5.0f, 2.0f, 10.0f);
				Fill_Triangle (graphics, brush, x - 5.0f, y - 5.0f, x + 3.5f, y, x - 5.0f, y + 5.0f);
				break;
			case PART_BACK:
				Fill_Triangle (graphics, brush, x + 1.5f, y - 5.0f, x - 6.0f, y, x + 1.5f, y + 5.0f);
				graphics.FillRectangle (&brush, x + 3.0f, y - 5.0f, 2.0f, 10.0f);
				break;
			case PART_FORWARD:
				Fill_Triangle (graphics, brush, x - 1.5f, y - 5.0f, x + 6.0f, y, x - 1.5f, y + 5.0f);
				graphics.FillRectangle (&brush, x - 5.0f, y - 5.0f, 2.0f, 10.0f);
				break;
			case PART_PLAY:
				if (m_Playing)
				{
					graphics.FillRectangle (&brush, x - 5.5f, y - 5.5f, 4.0f, 11.0f);
					graphics.FillRectangle (&brush, x + 1.5f, y - 5.5f, 4.0f, 11.0f);
				}
				else if (m_Reversed)
				{
					Fill_Triangle (graphics, brush, x + 4.0f, y - 6.5f, x - 7.0f, y, x + 4.0f, y + 6.5f);
				}
				else
				{
					Fill_Triangle (graphics, brush, x - 4.0f, y - 6.5f, x + 7.0f, y, x - 4.0f, y + 6.5f);
				}
				break;
			case PART_LOOP:
			{
				Gdiplus::Pen pen (To_Color (glyph_color), 1.7f);
				graphics.DrawArc (&pen, x - 5.2f, y - 5.2f, 10.4f, 10.4f, 40.0f, 290.0f);
				Fill_Triangle (graphics, brush, x + 1.5f, y - 3.8f, x + 7.3f, y - 5.2f, x + 6.2f, y + 0.6f);
				break;
			}
			case PART_REVERSE:
				Fill_Triangle (graphics, brush, x, y - 5.0f, x - 7.0f, y, x, y + 5.0f);
				Fill_Triangle (graphics, brush, x + 7.0f, y - 5.0f, x, y, x + 7.0f, y + 5.0f);
				break;
		}
	}

	const CRect &slider = m_Rects[PART_SLIDER];
	if (!slider.IsRectEmpty ())
	{
		const float track_y = slider.top + 12.0f;
		const float thumb_x = (float)Frame_To_X (m_Frame);
		Gdiplus::SolidBrush track (To_Color (colors.track));
		Gdiplus::SolidBrush accent (To_Color (colors.accent));
		graphics.FillRectangle (&track, (float)slider.left, track_y - 2.0f, (float)slider.Width (), 4.0f);
		graphics.FillRectangle (&accent, (float)slider.left, track_y - 2.0f, thumb_x - slider.left, 4.0f);

		CRect thumb (0, 0, 9, 14);
		thumb.OffsetRect ((int)thumb_x - 4, (int)track_y - 7);
		const bool hot = (m_Pressed == PART_SLIDER) || (m_Hot == PART_SLIDER && m_Pressed == PART_NONE);
		Fill_Rounded (graphics, thumb, 2.0f, colors.thumb, hot ? colors.accent : RGB (90, 90, 90));
	}
}


void
CAnimationBar::Draw_Texts (CDC &dc, const Palette &colors) const
{
	dc.SetBkMode (TRANSPARENT);
	CFont *old_font = dc.SelectObject (const_cast<CFont *>(&m_Font));

	dc.SetTextColor (colors.text);
	if (!m_Rects[PART_ANIMATION].IsRectEmpty ())
	{
		CRect rect = m_Rects[PART_ANIMATION];
		rect.DeflateRect (8, 0, 19, 0);
		dc.DrawText (Short_Name (m_AnimationName), &rect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
	}
	if (!m_Rects[PART_SPEED].IsRectEmpty ())
	{
		CRect rect = m_Rects[PART_SPEED];
		rect.DeflateRect (8, 0, 19, 0);
		dc.DrawText (Speed_Text (m_Speed), &rect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
	}
	if (!m_Rects[PART_FRAME].IsRectEmpty ())
	{
		CString text;
		text.Format ("%d", m_Frame);
		CRect rect = m_Rects[PART_FRAME];
		dc.DrawText (text, &rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

		dc.SetTextColor (colors.dim);
		text.Format ("/ %d", m_LastFrame);
		rect = m_Rects[PART_TOTAL];
		dc.DrawText (text, &rect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
	}

	const CRect &slider = m_Rects[PART_SLIDER];
	if (!slider.IsRectEmpty () && m_LastFrame > 0)
	{
		// Ticks at least 4 pixels apart, numbers at least 34
		static const int STEPS[] = { 1, 2, 5, 10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000 };
		int tick_step = STEPS[ARRAY_SIZE (STEPS) - 1];
		int label_step = tick_step;
		for (int index = ARRAY_SIZE (STEPS) - 1; index >= 0; index --)
		{
			const int spacing = ::MulDiv (slider.Width (), STEPS[index], m_LastFrame);
			if (spacing >= 4)
			{
				tick_step = STEPS[index];
			}
			if (spacing >= 34)
			{
				label_step = STEPS[index];
			}
		}

		dc.SelectObject (const_cast<CFont *>(&m_SmallFont));
		dc.SetTextColor (colors.dim);
		const int tick_top = slider.top + 18;
		for (int frame = 0; frame <= m_LastFrame; frame += tick_step)
		{
			const bool labelled = (frame % label_step) == 0;
			const int x = Frame_To_X (frame);
			dc.FillSolidRect (x, tick_top, 1, labelled ? 5 : 3, labelled ? colors.dim : colors.track);
			dc.SetBkMode (TRANSPARENT);

			// The last number takes the place of a regular one too close to it
			if (labelled && slider.right - x >= 24)
			{
				CString text;
				text.Format ("%d", frame);
				CRect rect (x - 20, tick_top + 5, x + 20, slider.bottom);
				dc.DrawText (text, &rect, DT_CENTER | DT_TOP | DT_SINGLELINE | DT_NOCLIP);
			}
		}

		CString text;
		text.Format ("%d", m_LastFrame);
		dc.FillSolidRect (slider.right, tick_top, 1, 5, colors.dim);
		dc.SetBkMode (TRANSPARENT);
		CRect rect (slider.right - 20, tick_top + 5, slider.right + 20, slider.bottom);
		dc.DrawText (text, &rect, DT_CENTER | DT_TOP | DT_SINGLELINE | DT_NOCLIP);
	}

	dc.SelectObject (old_font);
}


void
CAnimationBar::OnPaint ()
{
	CPaintDC paint_dc (this);
	CRect client;
	GetClientRect (&client);
	if (client.IsRectEmpty ())
	{
		return;
	}

	CDC memory_dc;
	CBitmap bitmap;
	memory_dc.CreateCompatibleDC (&paint_dc);
	bitmap.CreateCompatibleBitmap (&paint_dc, client.Width (), client.Height ());
	CBitmap *old_bitmap = memory_dc.SelectObject (&bitmap);

	const Palette colors;
	memory_dc.FillSolidRect (&client, colors.back);
	memory_dc.FillSolidRect (0, 0, client.Width (), 1, colors.edge);
	Draw_Shapes (memory_dc, colors);
	Draw_Texts (memory_dc, colors);
	paint_dc.BitBlt (0, 0, client.Width (), client.Height (), &memory_dc, 0, 0, SRCCOPY);
	memory_dc.SelectObject (old_bitmap);
}


BOOL
CAnimationBar::OnEraseBkgnd (CDC * /*dc*/)
{
	return TRUE;
}


void
CAnimationBar::OnSize (UINT type, int cx, int cy)
{
	CWnd::OnSize (type, cx, cy);
	Layout ();
	Invalidate (FALSE);
}


void
CAnimationBar::OnMouseMove (UINT /*flags*/, CPoint point)
{
	if (!m_TrackingLeave)
	{
		TRACKMOUSEEVENT track = { sizeof (TRACKMOUSEEVENT), TME_LEAVE, m_hWnd, 0 };
		m_TrackingLeave = (::TrackMouseEvent (&track) != FALSE);
	}

	const Part hot = Hit_Test (point);
	if (hot != m_Hot)
	{
		m_Hot = hot;
		Invalidate (FALSE);
	}
	if (m_Pressed == PART_SLIDER)
	{
		Seek_To_Point (point);
	}
}


LRESULT
CAnimationBar::OnMouseLeave (WPARAM /*wparam*/, LPARAM /*lparam*/)
{
	m_TrackingLeave = false;
	m_Hot = PART_NONE;
	Invalidate (FALSE);
	return 0;
}


void
CAnimationBar::OnLButtonDown (UINT /*flags*/, CPoint point)
{
	if (m_FrameEdit.IsWindowVisible ())
	{
		End_Frame_Edit (true);
	}

	m_Pressed = Hit_Test (point);
	if (m_Pressed == PART_NONE)
	{
		return;
	}
	if (m_Pressed == PART_ANIMATION || m_Pressed == PART_SPEED || m_Pressed == PART_FRAME)
	{
		// The lists and the frame box open on the press
		const Part part = m_Pressed;
		m_Pressed = PART_NONE;
		Activate (part);
		return;
	}

	SetCapture ();
	if (m_Pressed == PART_SLIDER)
	{
		Seek_To_Point (point);
	}
	Invalidate (FALSE);
}


void
CAnimationBar::OnLButtonUp (UINT /*flags*/, CPoint point)
{
	const Part part = m_Pressed;
	if (part == PART_NONE)
	{
		return;
	}
	::ReleaseCapture ();
	if (part != PART_SLIDER && Hit_Test (point) == part)
	{
		Activate (part);
	}
}


void
CAnimationBar::OnCaptureChanged (CWnd *wnd)
{
	m_Pressed = PART_NONE;
	Invalidate (FALSE);
	CWnd::OnCaptureChanged (wnd);
}


void
CAnimationBar::Activate (Part part)
{
	switch (part)
	{
		case PART_ANIMATION:
			Choose_Animation ();
			break;
		case PART_FIRST:
			m_Source->Go_To_Frame (0);
			break;
		case PART_BACK:
			m_Source->Step (-1);
			break;
		case PART_PLAY:
			m_Source->Play (!m_Playing);
			break;
		case PART_FORWARD:
			m_Source->Step (1);
			break;
		case PART_LAST:
			m_Source->Go_To_Frame (m_LastFrame);
			break;
		case PART_LOOP:
			m_Source->Set_Looping (!m_Looping);
			break;
		case PART_REVERSE:
			m_Source->Set_Reversed (!m_Reversed);
			break;
		case PART_FRAME:
			Begin_Frame_Edit ();
			break;
		case PART_SPEED:
			Choose_Speed ();
			break;
	}
	Sync ();
}


void
CAnimationBar::Seek_To_Point (CPoint point)
{
	const CRect &rect = m_Rects[PART_SLIDER];
	const int offset = std::min (std::max (0, (int)(point.x - rect.left)), rect.Width ());
	const int frame = ::MulDiv (offset, m_LastFrame, rect.Width ());
	m_Source->Go_To_Frame (frame);
	Sync ();
}


int
CAnimationBar::Choose_From_List (Part part, const std::vector<CString> &entries, int current)
{
	CMenu menu;
	menu.CreatePopupMenu ();
	for (size_t index = 0; index < entries.size (); index ++)
	{
		menu.AppendMenu (MF_STRING, index + 1, entries[index]);
	}
	if (current >= 0)
	{
		menu.CheckMenuRadioItem (current, current, current, MF_BYPOSITION);
	}

	CRect rect = m_Rects[part];
	ClientToScreen (&rect);
	return (int)menu.TrackPopupMenu (TPM_RETURNCMD | TPM_NONOTIFY | TPM_LEFTALIGN | TPM_BOTTOMALIGN, rect.left, rect.top, this) - 1;
}


void
CAnimationBar::Choose_Animation ()
{
	std::vector<CString> names;
	std::vector<CString> entries;
	m_Source->List_Animations (names);

	int current = -1;
	for (size_t index = 0; index < names.size (); index ++)
	{
		entries.push_back (Short_Name (names[index]));
		if (names[index] == m_AnimationName)
		{
			current = (int)index;
		}
	}

	const int choice = Choose_From_List (PART_ANIMATION, entries, current);
	if (choice >= 0 && choice != current)
	{
		m_Source->Choose_Animation (names[choice]);
	}
}


void
CAnimationBar::Choose_Speed ()
{
	std::vector<CString> entries;
	int current = -1;
	for (int index = 0; index < ARRAY_SIZE (SPEEDS); index ++)
	{
		entries.push_back (Speed_Text (SPEEDS[index]));
		if (::fabsf (SPEEDS[index] - m_Speed) < 0.005f)
		{
			current = index;
		}
	}

	const int choice = Choose_From_List (PART_SPEED, entries, current);
	if (choice >= 0)
	{
		m_Source->Set_Speed (SPEEDS[choice]);
	}
}


void
CAnimationBar::Begin_Frame_Edit ()
{
	// A playing animation would run away from the number that is typed
	m_Source->Go_To_Frame (m_Frame);

	CString text;
	text.Format ("%d", m_Frame);
	m_FrameEdit.SetWindowText (text);

	CClientDC dc (this);
	CFont *old_font = dc.SelectObject (&m_Font);
	const int height = dc.GetTextExtent ("0").cy;
	dc.SelectObject (old_font);

	CRect rect = m_Rects[PART_FRAME];
	rect.DeflateRect (2, (rect.Height () - height) / 2);
	m_FrameEdit.MoveWindow (&rect);
	m_FrameEdit.ShowWindow (SW_SHOW);
	m_FrameEdit.SetFocus ();
	m_FrameEdit.SetSel (0, -1);
}


void
CAnimationBar::End_Frame_Edit (bool commit)
{
	if (!m_FrameEdit.IsWindowVisible ())
	{
		return;
	}

	CString text;
	m_FrameEdit.GetWindowText (text);

	// Hiding the box takes its focus, which comes back here through OnFrameEditKillFocus
	const bool had_focus = (GetFocus () == &m_FrameEdit);
	m_FrameEdit.ShowWindow (SW_HIDE);
	if (had_focus)
	{
		m_Source->Focus_View ();
	}

	if (commit && !text.IsEmpty ())
	{
		m_Source->Go_To_Frame (::atoi (text));
	}
	Invalidate (FALSE);
	Sync ();
}


void
CAnimationBar::OnFrameEditKillFocus ()
{
	End_Frame_Edit (false);
}


BOOL
CAnimationBar::PreTranslateMessage (MSG *msg)
{
	if (m_ToolTip.m_hWnd != nullptr)
	{
		m_ToolTip.RelayEvent (msg);
	}

	// Keys typed into the frame box are text. The accelerators would take the digits and arrows.
	if (msg->message >= WM_KEYFIRST && msg->message <= WM_KEYLAST && msg->hwnd == m_FrameEdit.m_hWnd)
	{
		if (msg->message == WM_KEYDOWN && (msg->wParam == VK_RETURN || msg->wParam == VK_ESCAPE))
		{
			End_Frame_Edit (msg->wParam == VK_RETURN);
			return TRUE;
		}
		::TranslateMessage (msg);
		::DispatchMessage (msg);
		return TRUE;
	}
	return CWnd::PreTranslateMessage (msg);
}


HBRUSH
CAnimationBar::OnCtlColor (CDC *dc, CWnd * /*wnd*/, UINT /*ctl_color*/)
{
	const Palette colors;
	dc->SetTextColor (colors.text);
	dc->SetBkColor (colors.field);
	if (m_EditBrush.m_hObject == nullptr)
	{
		m_EditBrush.CreateSolidBrush (colors.field);
	}
	return m_EditBrush;
}


LRESULT
CAnimationBar::OnThemeChanged (WPARAM /*wparam*/, LPARAM /*lparam*/)
{
	m_EditBrush.DeleteObject ();
	Invalidate (FALSE);
	return 0;
}


IMPLEMENT_DYNCREATE(CGraphicPane, CWnd)

BEGIN_MESSAGE_MAP(CGraphicPane, CWnd)
	ON_WM_CREATE()
	ON_WM_SIZE()
	ON_WM_ERASEBKGND()
END_MESSAGE_MAP()


CGraphicPane::CGraphicPane ()
	: m_View (nullptr),
	  m_BarShown (false)
{
}


int
CGraphicPane::OnCreate (LPCREATESTRUCT create)
{
	if (CWnd::OnCreate (create) == -1)
	{
		return -1;
	}

	// The view deletes itself with its window, as it does in a splitter
	m_View = (CWnd *)RUNTIME_CLASS (CGraphicView)->CreateObject ();
	const CRect rect (0, 0, create->cx, create->cy);
	if (m_View == nullptr ||
		 !m_View->Create (nullptr, nullptr, AFX_WS_DEFAULT_VIEW & ~WS_BORDER, rect, this, AFX_IDW_PANE_FIRST + 1, (CCreateContext *)create->lpCreateParams) ||
		 !m_Bar.Create_Bar (this, &TheMainAnimation))
	{
		return -1;
	}
	return 0;
}


void
CGraphicPane::Show_Bar (bool show)
{
	if (show != m_BarShown)
	{
		m_BarShown = show;
		Layout ();
	}
}


void
CGraphicPane::Layout ()
{
	if (m_View == nullptr || m_View->m_hWnd == nullptr || m_Bar.m_hWnd == nullptr)
	{
		return;
	}

	CRect client;
	GetClientRect (&client);
	const int bar_height = m_BarShown ? std::min ((int)CAnimationBar::BAR_HEIGHT, client.Height ()) : 0;
	m_Bar.SetWindowPos (nullptr, 0, client.bottom - bar_height, client.Width (), bar_height,
		SWP_NOZORDER | SWP_NOACTIVATE | (m_BarShown ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
	m_View->MoveWindow (0, 0, client.Width (), client.Height () - bar_height);
}


void
CGraphicPane::OnSize (UINT type, int cx, int cy)
{
	CWnd::OnSize (type, cx, cy);
	Layout ();
}


BOOL
CGraphicPane::OnEraseBkgnd (CDC * /*dc*/)
{
	return TRUE;
}


CGraphicPane *
CViewSplitterWnd::Get_Graphic_Pane () const
{
	return (m_hWnd != nullptr) ? DYNAMIC_DOWNCAST (CGraphicPane, CWnd::FromHandlePermanent (::GetDlgItem (m_hWnd, IdFromRowCol (0, 1)))) : nullptr;
}


CWnd *
CViewSplitterWnd::GetPane (int row, int col) const
{
	if (col == 1)
	{
		CGraphicPane *pane = Get_Graphic_Pane ();
		return (pane != nullptr) ? pane->Get_View () : nullptr;
	}
	return CSplitterWnd::GetPane (row, col);
}


void
CViewSplitterWnd::SetActivePane (int row, int col, CWnd *wnd)
{
	// F6 has to reach the 3D view inside its pane
	CSplitterWnd::SetActivePane (row, col, (wnd != nullptr) ? wnd : GetPane (row, col));
}
