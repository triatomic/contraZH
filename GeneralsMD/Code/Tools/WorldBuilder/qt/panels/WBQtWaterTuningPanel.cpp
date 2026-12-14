// WBQtWaterTuningPanel.cpp -- see WBQtWaterTuningPanel.h.
#include "WBQtWaterTuningPanel.h"
#include "ui_WBQtWaterTuningPanel.h"
#include "WBQtWaterTuningBridge.h"
#include "WBQtMapIniEditorBridge.h"
#include "WBQtScrubSpinBox.h"
#include "WBQtWindowPos.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QColorDialog>
#include <QPushButton>
#include <QSlider>
#include <QStyle>
#include <QDir>
#include <QFile>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QRegularExpression>
#include <QScrollArea>
#include <QShortcut>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <string.h>

WBQtWaterTuningPanel *WBQtWaterTuningPanel::s_instance = NULL;

// Defined in WBQtBridge.cpp: the main window when inverted, else an invisible
// QWinWidget bridge rooted in the MFC frame. Never hide() the result.
QWidget *WBQt_CreateOwnerBridgeWidget(void *frameHwnd);

namespace
{
	QWidget *s_owner = NULL;	// owner for the floating panel (created on first open)

	const int kSaveDelayMs = 400;
	const int kSaveRetryMs = 1500;
	const int kSettleMs = 500;	// changes closer together than this are one undo step

	const int kLeadWidth = 18;
	const int kNameWidth = 178;
	const int kSpinWidth = 84;
	const int kChannelWidth = 44;
	const int kHandleWidth = 11;	// of a slider in the style sheet, with its border

	// What a set colour starts from when Water.ini leaves it unset, which is the game's own colour.
	const float kDeepColorStart[3] = { 7.0f, 62.0f, 107.0f };
	const float kShallowColorStart[3] = { 30.0f, 199.0f, 192.0f };

	const float *colourStart(const QString &key)
	{
		return (key == QLatin1String("ShaderWaterShallowColor")) ? kShallowColorStart : kDeepColorStart;
	}

	// The sections of each tab, as the FX tuner's pages have them. A bridge key named in none goes under Other.
	struct KeySection
	{
		const char *tab;
		const char *title;
		const char *keys;
	};

	const KeySection kSections[] =
	{
		{ "Water", "Colour",
			"ShaderWaterOpacity ShaderWaterClarity ShaderWaterMurk ShaderWaterDeepColor ShaderWaterShallowColor "
			"ShaderWaterFullDepthColor ShaderWaterCaustics TransparentWaterDepth TransparentWaterMinOpacity "
			"ShaderWaterTextureTint ShaderWaterTextureTintBrightness ShaderWaterTexturePattern ShaderWaterWaveShading "
			"ShaderWaterCrestGlow" },
		{ "Water", "Waves",
			"ShaderWaterWaveScale ShaderWaterWaveStrength ShaderWaterSwellHeight ShaderWaterAutoMeasure "
			"ShaderWaterEnclosedCalm ShaderWaterZoomCompensation ShaderWaterRefraction ShaderWaterSwellScale "
			"ShaderWaterSwellSpeed ShaderWaterOpenReach" },
		{ "Water", "Light",
			"ShaderWaterSpecular ShaderWaterSparkle ShaderWaterReflection ShaderWaterSpecularSpread ShaderWaterVirtualSun "
			"ShaderWaterPlanarStrength ShaderWaterPlanarDistortion ShaderWaterClearReflections ShaderWaterSoftShadows" },
		{ "Water", "Foam",
			"ShaderWaterFoamStrength ShaderWaterFoamDepth ShaderWaterShoreFoamDepth ShaderWaterShoreFoamSurge "
			"ShaderWaterWhitecaps" },
		{ "Water", "Other",
			"IsWater AdditiveBlending ShaderWaterStochasticSize ShaderWaterStochasticSeabed" },
		{ "Glint", "Sun glint", "TerrainGlintIntensity TerrainGlintGloss TerrainGlintAlbedo" },
		{ "Ground", "Noise", "GroundNoiseStrength GroundNoiseSize GroundNoiseTint GroundNoiseBrightness" },
		{ "Blend", "Height blend", "TerrainHeightBlendStrength TerrainHeightBlendSharpness" },
		{ "Sky", "Clouds",
			"SkyCloudSize SkyCloudCoverage SkyCloudSoftness SkyCloudBillow SkyCloudDetail SkyCloudChurn" },
		{ "Sky", "Shadow", "SkyCloudShadowStrength SkyCloudShadowTint" },
		{ "Sky", "Wind", "SkyCloudWindSpeed SkyCloudWindAngle" },
		{ "Fog", "Distance fog",
			"DistanceFog DistanceFogPreset DistanceFogColor DistanceFogStart DistanceFogEnd DistanceFogStrength "
			"DistanceFogSunInfluence" },
		{ "Colour grade", "Table", "ColorLut ColorLutStrength ColorLutChroma ColorLutLuma" },
		{ "Colour grade", "Colour",
			"ColorLutBrightness ColorLutContrast ColorLutSaturation ColorLutTint ColorLutVibrance ColorLutTechnicolor" },
		{ "Colour grade", "Levels",
			"ColorLutBlackPoint ColorLutWhitePoint ColorLutGamma ColorLutOutputBlack ColorLutOutputWhite" },
		{ "Colour grade", "Lens", "ColorLutVignette ColorLutVignetteRadius ColorLutGrain ColorLutDither" },
		{ "Weather", "Snow", "SnowEnabled SnowTexture SnowPointSprites SnowBoxDensity SnowBoxDimensions" },
		{ "Weather", "Movement", "SnowVelocity SnowAmplitude SnowFrequencyScaleX SnowFrequencyScaleY" },
		{ "Weather", "Flake size", "SnowPointSize SnowMinPointSize SnowMaxPointSize SnowQuadSize" },
	};

	// The start of a name that its tab repeats, which the rows dim.
	const char *const kPrefixes[] =
	{
		"ShaderWater", "TransparentWater", "TerrainGlint", "GroundNoise", "TerrainHeightBlend", "SkyCloud",
		"DistanceFog", "ColorLut", "Snow"
	};

	// The looks of the FX tuner's Water page. A look leaves the keys it does not name as they are.
	const char *const kPresetKeys[] =
	{
		"ShaderWaterClarity", "ShaderWaterWaveStrength", "ShaderWaterReflection", "ShaderWaterPlanarStrength",
		"ShaderWaterSpecular", "ShaderWaterSpecularSpread", "ShaderWaterSparkle", "ShaderWaterCaustics",
		"ShaderWaterCrestGlow", "ShaderWaterWhitecaps", "ShaderWaterFoamStrength"
	};

	const int kPresetKeyCount = sizeof(kPresetKeys) / sizeof(kPresetKeys[0]);

	struct Preset
	{
		const char *title;
		const char *help;
		float deep[3];
		float shallow[3];
		float values[kPresetKeyCount];	// in the order of kPresetKeys
	};

	const Preset kPresets[] =
	{
		{ "Lagoon", "Clear turquoise shallows, bright caustics and soft wind waves.",
			{ 7.0f, 62.0f, 107.0f }, { 30.0f, 199.0f, 192.0f },
			{ 1.0f, 0.38f, 3.0f, 0.3f, 1.0f, 0.3f, 0.6f, 1.0f, 0.35f, 0.0f, 0.15f } },
		{ "Deep sea", "Dark blue water that hides the seabed sooner, taller waves, glowing crests and whitecaps.",
			{ 4.0f, 31.0f, 60.0f }, { 23.0f, 133.0f, 133.0f },
			{ 0.35f, 0.66f, 3.5f, 0.3f, 1.0f, 0.4f, 0.8f, 0.4f, 0.5f, 0.9f, 0.15f } },
		{ "Lake", "Green, nearly still water that mirrors the sky and the scene strongly, with little foam.",
			{ 10.0f, 33.0f, 33.0f }, { 50.0f, 113.0f, 80.0f },
			{ 0.45f, 0.13f, 5.7f, 0.6f, 0.45f, 0.2f, 0.4f, 0.5f, 0.0f, 0.0f, 0.06f } },
	};

	const int kPresetCount = sizeof(kPresets) / sizeof(kPresets[0]);

	// The FX tuner's colours, and a light set for the light theme.
	struct Ink
	{
		const char *strong;		// the name of a changed key
		const char *text;
		const char *dim;		// the prefix of a name
		const char *missing;	// a key map.ini leaves out
		const char *amber;		// a changed value
		const char *amberDim;
		const char *mark;		// behind a word the filter matched
		const char *style[34];	// pairs of a token in kStyle and its colour
	};

	const Ink kDarkInk =
	{
		"#ffffff", "#dcdcdc", "#8d8d90", "#9a9a9a", "#e0b060", "#a08a60", "#5a4a1c",
		{ "@border", "#3f3f46", "@tabBack", "#252526", "@tabInk", "#9a9a9a", "@faceTop", "#434347",
			"@faceEnd", "#37373a", "@faceInk", "#dcdcdc", "@edge", "#1f1f21", "@hoverTop", "#4c4c51",
			"@hoverEnd", "#3f3f43", "@down", "#2f2f32", "@offFace", "#333336", "@offInk", "#787878",
			"@groove", "#47474c", "@handle", "#5c5c61", "@section", "#38383c", "@accent", "#9cdcfe",
			"@hoverRow", "#37373b" }
	};

	const Ink kLightInk =
	{
		"#000000", "#202020", "#75787e", "#66696f", "#945800", "#a98a58", "#ffe9a8",
		{ "@border", "#c3c6cc", "@tabBack", "#e6e8ec", "@tabInk", "#55585e", "@faceTop", "#fcfcfd",
			"@faceEnd", "#e9ebee", "@faceInk", "#202020", "@edge", "#b0b4ba", "@hoverTop", "#ffffff",
			"@hoverEnd", "#f3f5f8", "@down", "#d8dbe0", "@offFace", "#ededef", "@offInk", "#9a9a9a",
			"@groove", "#c6c9cf", "@handle", "#a4a8ae", "@section", "#e2e5ea", "@accent", "#0b5c94",
			"@hoverRow", "#e9edf2" }
	};

	const Ink *s_ink = &kDarkInk;

	const char *const kStyle =
		"QTabWidget::pane { border: 1px solid @border; }"
		"QTabBar { qproperty-drawBase: 0; }"
		"QTabBar::tab { background: @tabBack; color: @tabInk; padding: 5px 11px;"
		" border: 1px solid @border; border-top: 2px solid @border; border-bottom: none; }"
		"QTabBar::tab:hover { background: @section; color: @faceInk; }"
		"QTabBar::tab:selected { background: #0e639c; color: #ffffff; border-color: #3ea0e8; }"
		"QTabBar::tab:disabled { color: @offInk; }"
		"QPushButton, QToolButton { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 @faceTop, stop:1 @faceEnd);"
		" color: @faceInk; border: 1px solid @edge; border-radius: 2px; }"
		"QPushButton { padding: 3px 10px; min-height: 15px; }"
		"QToolButton { padding: 1px; }"
		"QPushButton:hover, QToolButton:hover { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 @hoverTop, stop:1 @hoverEnd); }"
		"QPushButton:focus, QToolButton:focus { border-color: #5d7f99; }"
		"QPushButton:pressed, QToolButton:pressed { background: @down; }"
		"QPushButton:disabled, QToolButton:disabled { background: @offFace; color: @offInk; }"
		"QLineEdit QToolButton { background: transparent; border: none; padding: 0; }"
		"QCheckBox::indicator { width: 12px; height: 12px; border: 1px solid #808080; border-radius: 2px; background: palette(base); }"
		"QCheckBox::indicator:checked { background: #007acc; border-color: #3ea0e8; }"
		"QCheckBox::indicator:disabled { border-color: @groove; }"
		"QCheckBox::indicator:checked:disabled { background: #5f7c90; }"
		"QSlider::groove:horizontal { height: 3px; border-radius: 1px; background: @groove; }"
		"QSlider::sub-page:horizontal { height: 3px; border-radius: 1px; background: #1f8ad8; }"
		"QSlider::sub-page:horizontal:disabled { background: @groove; }"
		"QSlider::handle:horizontal { width: 9px; margin: -5px 0; background: @handle; border: 1px solid @edge; border-radius: 2px; }"
		"QSlider::handle:horizontal:hover, QSlider::handle:horizontal:focus { background: #77777d; }"
		"QSlider::handle:horizontal:disabled { background: @offFace; }"
		"QScrollBar:vertical { background: transparent; width: 10px; margin: 0; }"
		"QScrollBar::handle:vertical { background: @handle; border-radius: 3px; margin: 1px 2px; min-height: 28px; }"
		"QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { width: 0; height: 0; }"
		"QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }"
		"QFrame#card { border: 1px solid @border; border-radius: 4px; }"
		"QPushButton#section { background: @section; border: none; text-align: left; padding: 4px 8px 4px 6px; color: @accent; }"
		"QPushButton#section:hover { background: @hoverEnd; }"
		"QPushButton#link { background: transparent; border: none; text-align: left; padding: 2px 0; color: @accent; }"
		"QPushButton#link:hover, QPushButton#link:focus { text-decoration: underline; }"
		"QWidget#row:hover { background: @hoverRow; border-radius: 2px; }";

	QString styleFor(const Ink &ink)
	{
		QString style = QLatin1String(kStyle);
		for (int i = 0; i < (int)(sizeof(ink.style) / sizeof(ink.style[0])); i += 2)
		{
			style.replace(QRegularExpression(QString::fromLatin1(ink.style[i]) + "\\b"), QLatin1String(ink.style[i + 1]));
		}
		return style;
	}

	QString coloured(const QString &text, const char *colour)
	{
		return QString("<span style=\"color:%1\">%2</span>").arg(QLatin1String(colour), text);
	}

	// The INI file a map.ini block overrides.
	QString sourceOf(const QString &block)
	{
		return block == "WaterTransparency" ? "Water.ini" : block == "Weather" ? "Weather.ini" : "GameData.ini";
	}

	bool sameValue(float a, float b)
	{
		return qAbs(a - b) <= 1.0e-6f * qMax(1.0f, qAbs(a));
	}

	// A channel of a colour, or of the game's own colour while it is unset.
	float shownChannel(const QString &key, const float value[3], int channel)
	{
		return (value[channel] < 0.0f) ? colourStart(key)[channel] : value[channel];
	}

	void tint(QWidget *widget, const char *colour)
	{
		QPalette palette = widget->palette();
		const QColor ink = QColor(QLatin1String(colour));
		palette.setColor(QPalette::Active, QPalette::Text, ink);
		palette.setColor(QPalette::Inactive, QPalette::Text, ink);
		palette.setColor(QPalette::Active, QPalette::WindowText, ink);
		palette.setColor(QPalette::Inactive, QPalette::WindowText, ink);
		widget->setPalette(palette);
	}

	int decimalsOf(double value)
	{
		const QString text = QString::number(value, 'g', 6);
		if (text.contains('e'))
		{
			return 6;
		}
		const int dot = text.indexOf('.');
		return (dot < 0) ? 0 : text.size() - dot - 1;
	}

	//----------------------------------------------------------------------------------------
	// A WaterTransparency or GameData block of a map.ini, as text.
	//----------------------------------------------------------------------------------------

	struct Block
	{
		bool found;
		int bodyStart;	// first character after the header line
		int bodyEnd;	// first character of the End line
	};

	Block findBlock(const QString &text, const QString &name)
	{
		const QRegularExpression header("^[ \\t]*" + QRegularExpression::escape(name) + "\\b[^\\n]*\\n",
			QRegularExpression::MultilineOption);
		static const QRegularExpression word("^[ \\t]*(\\w+)[ \\t]*(?:;[^\\n]*)?\\r?$",
			QRegularExpression::MultilineOption);

		Block block = { false, 0, 0 };
		const QRegularExpressionMatch head = header.match(text);
		if (!head.hasMatch())
		{
			return block;
		}

		// A line of one word other than End opens a nested block, which has an End of its own.
		int depth = 0;
		QRegularExpressionMatchIterator lines = word.globalMatch(text, head.capturedEnd());
		while (lines.hasNext())
		{
			const QRegularExpressionMatch line = lines.next();
			if (line.captured(1) != "End")
			{
				++depth;
				continue;
			}
			if (depth == 0)
			{
				block.found = true;
				block.bodyStart = head.capturedEnd();
				block.bodyEnd = line.capturedStart();
				return block;
			}
			--depth;
		}
		return block;
	}

	// Captures: 1 the "Key = " lead, 2 the value, 3 the blanks before a comment or the line end.
	QRegularExpression keyPattern(const QString &key)
	{
		return QRegularExpression("^([ \\t]*" + QRegularExpression::escape(key)
			+ "[ \\t]*=[ \\t]*)([^;\\r\\n]*?)([ \\t]*)(?=;|\\r?$)",
			QRegularExpression::MultilineOption);
	}

	// The key's value text, or a null string when the block does not set it.
	QString readValue(const QString &body, const QString &key)
	{
		const QRegularExpressionMatch m = keyPattern(key).match(body);
		if (!m.hasMatch())
		{
			return QString();
		}
		const QString value = m.captured(2);
		return value.isNull() ? QString("") : value;
	}

	void writeValue(QString &body, const QString &key, const QString &value, const QString &nl)
	{
		const QRegularExpressionMatch m = keyPattern(key).match(body);
		if (m.hasMatch())
		{
			// Padding keeps a trailing comment in its column.
			QString pad;
			const int after = m.capturedEnd(3);
			if (after < body.size() && body.at(after) == ';')
			{
				const int width = m.capturedLength(2) + m.capturedLength(3) - value.size();
				pad = QString(qMax(1, width), ' ');
			}
			body.replace(m.capturedStart(2), after - m.capturedStart(2), value + pad);
			return;
		}

		// A new key takes the indent of the block's last line.
		static const QRegularExpression indented("^([ \\t]+)\\S[^\\n]*\\n?\\z",
			QRegularExpression::MultilineOption);
		const QRegularExpressionMatch last = indented.match(body);
		const QString indent = last.hasMatch() ? last.captured(1) : QString("  ");
		if (!body.isEmpty() && !body.endsWith('\n'))
		{
			body += nl;
		}
		body += indent + key + " = " + value + nl;
	}

	void removeValue(QString &body, const QString &key)
	{
		const QRegularExpression line("^[ \\t]*" + QRegularExpression::escape(key)
			+ "[ \\t]*=[^\\n]*\\n?", QRegularExpression::MultilineOption);
		const QRegularExpressionMatch m = line.match(body);
		if (m.hasMatch())
		{
			body.remove(m.capturedStart(), m.capturedLength());
		}
	}

	// Writes one block's pending keys into the file text. False when the block is absent and no key needs it.
	bool editBlock(QString &text, const QString &name, const QMap<QString, QString> &pending, const QString &nl)
	{
		bool anyWrite = false;
		QMap<QString, QString>::const_iterator it;
		for (it = pending.constBegin(); it != pending.constEnd(); ++it)
		{
			if (!it.value().isNull())
			{
				anyWrite = true;
			}
		}

		Block block = findBlock(text, name);
		if (!block.found)
		{
			if (!anyWrite)
			{
				return false;
			}
			if (!text.isEmpty())
			{
				text += text.endsWith('\n') ? nl : nl + nl;
			}
			text += name + nl;
			block.bodyStart = text.size();
			block.bodyEnd = text.size();
			text += "End" + nl;
		}

		QString body = text.mid(block.bodyStart, block.bodyEnd - block.bodyStart);
		for (it = pending.constBegin(); it != pending.constEnd(); ++it)
		{
			if (it.value().isNull())
			{
				removeValue(body, it.key());
			}
			else
			{
				writeValue(body, it.key(), it.value(), nl);
			}
		}
		text.replace(block.bodyStart, block.bodyEnd - block.bodyStart, body);
		return true;
	}

	bool parseValue(int kind, const QString &raw, float value[3])
	{
		const QString text = raw.trimmed();
		switch (kind)
		{
			case WBQT_WATER_FLOAT:
			{
				bool ok = false;
				const float parsed = text.section(QRegularExpression("\\s"), 0, 0).toFloat(&ok);
				if (ok)
				{
					value[0] = parsed;
				}
				return ok;
			}
			case WBQT_WATER_BOOL:
			{
				if (text.compare("yes", Qt::CaseInsensitive) == 0)
				{
					value[0] = 1.0f;
					return true;
				}
				if (text.compare("no", Qt::CaseInsensitive) == 0)
				{
					value[0] = 0.0f;
					return true;
				}
				return false;
			}
			case WBQT_WATER_COLOR:
			{
				static const QRegularExpression rgb("R:\\s*(\\d+)\\s+G:\\s*(\\d+)\\s+B:\\s*(\\d+)");
				const QRegularExpressionMatch m = rgb.match(text);
				if (!m.hasMatch())
				{
					return false;
				}
				for (int c = 0; c < 3; ++c)
				{
					value[c] = m.captured(c + 1).toFloat();
				}
				return true;
			}
		}
		return false;
	}

	// A text value is its first word, which is all a file name or None is.
	QString firstWord(const QString &raw)
	{
		return raw.trimmed().section(QRegularExpression("\\s"), 0, 0);
	}

	QStringList tableNames()
	{
		char buf[4096];
		WBQtWaterTuning_ListTables(buf, sizeof(buf));
		return QString::fromLocal8Bit(buf).split('\n', QString::SkipEmptyParts);
	}

	// A button at the end of a row. It keeps its place while hidden, so a slider keeps its length under a drag.
	QToolButton *smallButton(QWidget *parent, const QChar &symbol, int row)
	{
		QToolButton *button = new QToolButton(parent);
		button->setText(QString(symbol));
		button->setFixedSize(22, 21);
		button->setFocusPolicy(Qt::NoFocus);
		button->setProperty("row", row);
		QSizePolicy policy = button->sizePolicy();
		policy.setRetainSizeWhenHidden(true);
		button->setSizePolicy(policy);
		return button;
	}
}

// A slider with a tick under it at the inherited value.
class WBQtKeySlider : public QSlider
{
public:
	explicit WBQtKeySlider(QWidget *parent)
		: QSlider(Qt::Horizontal, parent),
		  m_tick(0)
	{
	}

	void setTick(int tick)
	{
		m_tick = tick;
		update();
	}

protected:
	virtual void paintEvent(QPaintEvent *event)
	{
		QSlider::paintEvent(event);
		const int x = QStyle::sliderPositionFromValue(minimum(), maximum(), m_tick, width() - kHandleWidth) + kHandleWidth / 2;
		const int y = height() / 2 + 6;
		QPainter painter(this);
		painter.setPen(QColor(QLatin1String(s_ink->missing)));
		painter.drawLine(x, y, x, y + 3);
	}

private:
	int m_tick;
};

WBQtWaterTuningPanel::State::State()
	: inFile(false)
{
	for (int c = 0; c < 3; ++c)
	{
		value[c] = 0.0f;
	}
}

bool WBQtWaterTuningPanel::State::operator==(const State &other) const
{
	return sameValue(value[0], other.value[0]) && sameValue(value[1], other.value[1]) &&
		sameValue(value[2], other.value[2]) && text == other.text && inFile == other.inFile;
}

WBQtWaterTuningPanel::Row::Row()
	: index(0),
	  kind(WBQT_WATER_FLOAT),
	  tab(0),
	  section(0),
	  lo(0.0f),
	  hi(1.0f),
	  step(1.0f),
	  advanced(false),
	  bursting(false),
	  host(NULL),
	  lead(NULL),
	  name(NULL),
	  check(NULL),
	  combo(NULL),
	  swatch(NULL),
	  unfold(NULL),
	  channels(NULL),
	  undo(NULL),
	  reset(NULL)
{
	for (int c = 0; c < 3; ++c)
	{
		spin[c] = NULL;
		slider[c] = NULL;
	}
}

WBQtWaterTuningPanel::Section::Section()
	: tab(0),
	  open(true),
	  allKeys(false),
	  host(NULL),
	  header(NULL),
	  count(NULL),
	  body(NULL),
	  more(NULL)
{
}

WBQtWaterTuningPanel::Tab::Tab()
	: scroll(NULL),
	  sections(NULL),
	  heading(NULL)
{
}

WBQtWaterTuningPanel::WBQtWaterTuningPanel(QWidget *owner)
	: QWidget(owner, Qt::Tool),
	  m_ui(new Ui::WBQtWaterTuningPanel),
	  m_saveTimer(new QTimer(this)),
	  m_settleTimer(new QTimer(this)),
	  m_updating(false),
	  m_styled(false),
	  m_dark(false),
	  m_helpRow(-1),
	  m_advancedCheck(NULL),
	  m_waterNotice(NULL)
{
	// The filter, the help card and the save row live in WBQtWaterTuningPanel.ui; the tabs come from the bridge's key table.
	m_ui->setupUi(this);
	WBQtWindowPos_Track(this, "WaterTuning");

	// Room for a key's name, two lines of help and its facts, so the card keeps its height.
	m_ui->helpLabel->setText("<b>1</b><br>2<br>3<br>4");
	m_ui->helpLabel->setFixedHeight(m_ui->helpLabel->sizeHint().height());

	buildRows();
	applyStyle();
	arrange();

	m_saveTimer->setSingleShot(true);
	m_settleTimer->setSingleShot(true);
	m_settleTimer->setInterval(kSettleMs);
	connect(m_saveTimer, SIGNAL(timeout()), this, SLOT(onSaveTimer()));
	connect(m_settleTimer, SIGNAL(timeout()), this, SLOT(onSettleTimer()));
	connect(m_ui->filterEdit, SIGNAL(textChanged(QString)), this, SLOT(onFilterChanged(QString)));
	connect(m_ui->saveWhileChangingCheck, SIGNAL(toggled(bool)), this, SLOT(onSaveWhileChangingToggled(bool)));
	connect(m_ui->saveButton, SIGNAL(clicked()), this, SLOT(onSaveClicked()));
	new QShortcut(QKeySequence(QKeySequence::Find), this, SLOT(onFilterShortcut()));
	new QShortcut(QKeySequence(QKeySequence::Undo), this, SLOT(onUndoShortcut()));

	s_instance = this;
}

WBQtWaterTuningPanel::~WBQtWaterTuningPanel()
{
	if (s_instance == this)
	{
		s_instance = NULL;
	}
	delete m_ui;
}

// A page with its heading over a scrolling column of sections.
int WBQtWaterTuningPanel::addTab(const QString &title, const QString &block, bool advanced)
{
	Tab tab;
	tab.title = title;
	tab.block = block;

	QWidget *page = new QWidget(m_ui->tabs);
	QVBoxLayout *layout = new QVBoxLayout(page);
	QHBoxLayout *top = new QHBoxLayout;
	layout->addLayout(top);
	tab.heading = new QLabel(page);
	tab.heading->setTextFormat(Qt::RichText);
	top->addWidget(tab.heading, 1);
	if (advanced)
	{
		m_advancedCheck = new QCheckBox(tr("Advanced keys"), page);
		m_advancedCheck->setObjectName("advancedCheck");
		m_advancedCheck->setToolTip(tr("Show every water key, not only the main ones"));
		connect(m_advancedCheck, SIGNAL(toggled(bool)), this, SLOT(onAdvancedToggled(bool)));
		top->addWidget(m_advancedCheck);
	}
	if (block == "WaterTransparency")
	{
		addPresets(layout);
	}

	tab.scroll = new QScrollArea(page);
	tab.scroll->setFrameShape(QFrame::NoFrame);
	tab.scroll->setWidgetResizable(true);
	tab.scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	QWidget *column = new QWidget(tab.scroll);
	tab.sections = new QVBoxLayout(column);
	tab.sections->setContentsMargins(0, 0, 4, 0);
	tab.sections->setSpacing(4);
	tab.sections->setAlignment(Qt::AlignTop);
	tab.scroll->setWidget(column);
	layout->addWidget(tab.scroll, 1);

	m_ui->tabs->addTab(page, title);
	m_tabs.append(tab);
	return m_tabs.size() - 1;
}

void WBQtWaterTuningPanel::addPresets(QVBoxLayout *page)
{
	QWidget *host = page->parentWidget();
	QHBoxLayout *looks = new QHBoxLayout;
	page->addLayout(looks);
	looks->addWidget(new QLabel(tr("Presets"), host));
	for (int i = 0; i < kPresetCount; ++i)
	{
		QPushButton *button = new QPushButton(QLatin1String(kPresets[i].title), host);
		button->setToolTip(tr("%1 Sets the two water colours and %2 more keys.")
			.arg(QLatin1String(kPresets[i].help)).arg(kPresetKeyCount));
		button->setProperty("preset", i);
		connect(button, SIGNAL(clicked()), this, SLOT(onPresetClicked()));
		looks->addWidget(button);
	}
	looks->addStretch(1);

	m_waterNotice = new QLabel(host);
	m_waterNotice->setWordWrap(true);
	page->addWidget(m_waterNotice);
}

int WBQtWaterTuningPanel::addSection(int tab, const QString &title)
{
	const int index = m_sections.size();
	Section section;
	section.title = title;
	section.tab = tab;

	section.host = new QWidget(m_tabs[tab].sections->parentWidget());
	QVBoxLayout *layout = new QVBoxLayout(section.host);
	layout->setContentsMargins(0, 2, 0, 2);
	layout->setSpacing(0);

	section.header = new QPushButton(section.host);
	section.header->setObjectName("section");
	section.header->setProperty("section", index);
	QHBoxLayout *line = new QHBoxLayout(section.header);
	line->setContentsMargins(0, 0, 8, 0);
	line->addStretch(1);
	section.count = new QLabel(section.header);
	section.count->setTextFormat(Qt::RichText);
	section.count->setAttribute(Qt::WA_TransparentForMouseEvents);
	line->addWidget(section.count);
	connect(section.header, SIGNAL(clicked()), this, SLOT(onSectionClicked()));
	layout->addWidget(section.header);

	section.body = new QWidget(section.host);
	QVBoxLayout *body = new QVBoxLayout(section.body);
	body->setContentsMargins(0, 3, 0, 5);
	body->setSpacing(1);
	QHBoxLayout *link = new QHBoxLayout;
	body->addLayout(link);
	link->setContentsMargins(kLeadWidth + 8, 0, 0, 0);
	section.more = new QPushButton(section.body);
	section.more->setObjectName("link");
	section.more->setProperty("section", index);
	connect(section.more, SIGNAL(clicked()), this, SLOT(onMoreClicked()));
	link->addWidget(section.more);
	link->addStretch(1);
	layout->addWidget(section.body);

	m_tabs[tab].sections->addWidget(section.host);
	m_sections.append(section);
	return index;
}

void WBQtWaterTuningPanel::addSlider(Row &row, int r, int channel, QHBoxLayout *line)
{
	QWidget *host = line->parentWidget();
	const QString name = row.kind == WBQT_WATER_COLOR ? row.key + QChar("RGB"[channel]) : row.key;
	WBQtKeySlider *slider = new WBQtKeySlider(host);
	slider->setObjectName(name + "Slider");
	slider->setRange(0, qMax(1, qRound((row.hi - row.lo) / row.step)));
	slider->setMinimumWidth(60);

	WBQtScrubSpinBox *spin = new WBQtScrubSpinBox(host);
	spin->setObjectName(name + "Value");
	spin->setKeyboardTracking(false);
	spin->setFixedWidth(kSpinWidth);
	if (row.kind == WBQT_WATER_COLOR)
	{
		spin->setRange(row.lo, row.hi);
	}
	else
	{
		// Typed and loaded values can exceed the slider's normal tuning range.
		const double minimum = row.block == "Weather" ? row.lo : (row.lo < 0.0f) ? row.lo * 10.0 - 10.0 : 0.0;
		spin->setRange(minimum, row.hi * 10.0 + 10.0);
	}
	spin->setSingleStep(row.step);
	spin->setDecimals(decimalsOf(row.step));

	QWidget *controls[] = { slider, spin };
	for (int i = 0; i < 2; ++i)
	{
		controls[i]->setAccessibleName(name);
		controls[i]->setProperty("row", r);
		controls[i]->setProperty("channel", channel);
		controls[i]->setFocusPolicy(Qt::StrongFocus);
		controls[i]->installEventFilter(this);
	}
	// The spin box's line edit gets the keys first.
	spin->findChild<QLineEdit *>()->installEventFilter(this);

	line->addWidget(slider, 1);
	line->addWidget(spin);
	connect(slider, SIGNAL(valueChanged(int)), this, SLOT(onSliderChanged(int)));
	connect(spin, SIGNAL(valueChanged(double)), this, SLOT(onSpinChanged(double)));
	row.slider[channel] = slider;
	row.spin[channel] = spin;
}

void WBQtWaterTuningPanel::addRow(int section, int r)
{
	Row &row = m_rows[r];
	row.section = section;
	m_sections[section].rows.append(r);

	QWidget *body = m_sections[section].body;
	row.host = new QWidget(body);
	row.host->setObjectName("row");
	row.host->setProperty("row", r);
	row.host->setAttribute(Qt::WA_StyledBackground);
	row.host->setAttribute(Qt::WA_Hover);
	row.host->setToolTip("<p>" + row.help.toHtmlEscaped() + "</p>");
	row.host->installEventFilter(this);
	QVBoxLayout *outer = new QVBoxLayout(row.host);
	outer->setContentsMargins(2, 1, 2, 1);
	outer->setSpacing(2);
	QHBoxLayout *line = new QHBoxLayout;
	outer->addLayout(line);
	line->setSpacing(6);

	row.lead = new QLabel(row.host);
	row.lead->setFixedWidth(kLeadWidth);
	row.lead->setAlignment(Qt::AlignCenter);
	line->addWidget(row.lead);
	row.name = new QLabel(row.host);
	row.name->setTextFormat(Qt::RichText);
	row.name->setFixedWidth(kNameWidth);
	line->addWidget(row.name);

	switch (row.kind)
	{
		case WBQT_WATER_FLOAT:
		{
			addSlider(row, r, 0, line);
			break;
		}
		case WBQT_WATER_BOOL:
		{
			row.check = new QCheckBox(row.host);
			row.check->setObjectName(row.key + "Check");
			row.check->setAccessibleName(row.key);
			row.check->setProperty("row", r);
			connect(row.check, SIGNAL(toggled(bool)), this, SLOT(onCheckToggled(bool)));
			line->addWidget(row.check);
			line->addStretch(1);
			break;
		}
		case WBQT_WATER_COLOR:
		{
			row.swatch = new QPushButton(row.host);
			row.swatch->setObjectName(row.key + "Colour");
			row.swatch->setAccessibleName(row.key);
			row.swatch->setProperty("row", r);
			connect(row.swatch, SIGNAL(clicked()), this, SLOT(onColourClicked()));
			line->addWidget(row.swatch, 1);
			row.unfold = new QToolButton(row.host);
			row.unfold->setObjectName(row.key + "Unfold");
			row.unfold->setToolTip(tr("Red, green and blue sliders"));
			row.unfold->setProperty("row", r);
			row.unfold->setText(QString("RGB ") + QChar(0x25BE));
			row.unfold->setFixedSize(row.unfold->fontMetrics().horizontalAdvance(row.unfold->text()) + 14,
				row.unfold->fontMetrics().height() + 5);
			connect(row.unfold, SIGNAL(clicked()), this, SLOT(onUnfoldClicked()));
			line->addWidget(row.unfold);

			static const char *const words[3] = { "Red", "Green", "Blue" };
			row.channels = new QWidget(row.host);
			QVBoxLayout *column = new QVBoxLayout(row.channels);
			column->setContentsMargins(kLeadWidth + kNameWidth + 12, 0, 56, 4);
			column->setSpacing(1);
			for (int c = 0; c < 3; ++c)
			{
				QHBoxLayout *channel = new QHBoxLayout;
				column->addLayout(channel);
				QLabel *word = new QLabel(QLatin1String(words[c]), row.channels);
				word->setFixedWidth(kChannelWidth);
				channel->addWidget(word);
				addSlider(row, r, c, channel);
			}
			row.channels->hide();
			outer->addWidget(row.channels);
			break;
		}
		default:
		{
			row.combo = new QComboBox(row.host);
			row.combo->setObjectName(row.key + "Combo");
			row.combo->setAccessibleName(row.key);
			row.combo->setProperty("row", r);
			if (row.kind == WBQT_WATER_CHOICE)
			{
				WBQtWaterTuningDesc desc;
				WBQtWaterTuning_GetDesc(row.index, &desc);
				for (int choice = 0; desc.choices != NULL && desc.choices[choice] != NULL; ++choice)
				{
					row.combo->addItem(QString::fromLatin1(desc.choices[choice]));
				}
				connect(row.combo, SIGNAL(activated(int)), this, SLOT(onChoiceChosen(int)));
			}
			else
			{
				row.combo->setEditable(true);
				row.combo->setInsertPolicy(QComboBox::NoInsert);
				row.combo->lineEdit()->setProperty("row", r);
				row.combo->lineEdit()->installEventFilter(this);
				row.combo->addItem("None");
				if (row.block == "Weather")
				{
					row.combo->addItem("EXSnowFlake.tga");
				}
				else
				{
					row.combo->addItems(tableNames());
				}
				connect(row.combo, SIGNAL(activated(int)), this, SLOT(onTextChosen()));
				connect(row.combo->lineEdit(), SIGNAL(editingFinished()), this, SLOT(onTextChosen()));
			}
			row.combo->setFocusPolicy(Qt::StrongFocus);
			row.combo->installEventFilter(this);
			line->addWidget(row.combo, 1);
			break;
		}
	}

	row.undo = smallButton(row.host, QChar(0x21B6), r);
	row.undo->setObjectName(row.key + "Undo");
	row.undo->setAccessibleName(tr("Undo %1").arg(row.key));
	connect(row.undo, SIGNAL(clicked()), this, SLOT(onUndoClicked()));
	line->addWidget(row.undo);
	row.reset = smallButton(row.host, QChar(0x27F2), r);
	row.reset->setObjectName(row.key + "Reset");
	row.reset->setAccessibleName(tr("Reset %1").arg(row.key));
	row.reset->setToolTip(tr("Remove the key from map.ini, so the map follows %1").arg(sourceOf(row.block)));
	connect(row.reset, SIGNAL(clicked()), this, SLOT(onResetClicked()));
	line->addWidget(row.reset);

	// Above the section's link to its advanced keys.
	QVBoxLayout *rows = static_cast<QVBoxLayout *>(body->layout());
	rows->insertWidget(rows->count() - 1, row.host);
}

void WBQtWaterTuningPanel::buildRows()
{
	QMap<QString, int> tabs;
	QMap<QString, int> waiting;	// the rows no section has taken yet
	const int count = WBQtWaterTuning_Count();
	m_rows.reserve(count);
	for (int i = 0; i < count; ++i)
	{
		WBQtWaterTuningDesc desc;
		if (!WBQtWaterTuning_GetDesc(i, &desc))
		{
			continue;
		}
		Row row;
		row.index = i;
		row.kind = desc.kind;
		row.key = QString::fromLatin1(desc.key);
		row.block = QString::fromLatin1(desc.block);
		row.help = QString::fromLatin1(desc.help);
		row.lo = desc.lo;
		row.hi = desc.hi;
		row.step = desc.step;
		row.advanced = desc.advanced != 0;

		const bool water = (row.block == "WaterTransparency");
		const QString title = water ? QString("Water") : QString::fromLatin1(desc.group);
		if (!tabs.contains(title))
		{
			tabs[title] = addTab(title, row.block, water);
		}
		row.tab = tabs[title];
		waiting[row.key] = m_rows.size();
		m_rows.append(row);
	}

	for (int i = 0; i < (int)(sizeof(kSections) / sizeof(kSections[0])); ++i)
	{
		const QString title = QLatin1String(kSections[i].tab);
		if (!tabs.contains(title))
		{
			continue;
		}
		const int section = addSection(tabs[title], QLatin1String(kSections[i].title));
		const QStringList keys = QString::fromLatin1(kSections[i].keys).split(' ');
		for (int k = 0; k < keys.size(); ++k)
		{
			if (waiting.contains(keys[k]))
			{
				addRow(section, waiting.take(keys[k]));
			}
		}
	}

	for (int r = 0; r < m_rows.size(); ++r)
	{
		if (!waiting.contains(m_rows[r].key))
		{
			continue;
		}
		int section = -1;
		for (int s = 0; s < m_sections.size(); ++s)
		{
			if (m_sections[s].tab == m_rows[r].tab && m_sections[s].title == "Other")
			{
				section = s;
			}
		}
		addRow(section < 0 ? addSection(m_rows[r].tab, "Other") : section, r);
	}
}

// Takes the colours of the theme in use.
void WBQtWaterTuningPanel::applyStyle()
{
	const bool dark = qApp->palette().color(QPalette::Window).lightness() < 128;
	if (m_styled && dark == m_dark)
	{
		return;
	}
	m_styled = true;
	m_dark = dark;
	s_ink = dark ? &kDarkInk : &kLightInk;
	setStyleSheet(styleFor(*s_ink));
	for (int r = 0; r < m_rows.size(); ++r)
	{
		showRow(r);
	}
	updateWaterAvailability();
	showCounts();
	showHelp(m_helpRow);
}

// A filter shows its hits on every tab. Without one, advanced keys wait behind their section's link unless map.ini sets them.
void WBQtWaterTuningPanel::arrange()
{
	const bool filtering = !m_filterWords.isEmpty();
	QVector<int> hits(m_tabs.size(), 0);
	for (int s = 0; s < m_sections.size(); ++s)
	{
		Section &section = m_sections[s];
		int shown = 0;
		for (int i = 0; i < section.rows.size(); ++i)
		{
			const Row &row = m_rows[section.rows[i]];
			bool show = filtering || m_advancedCheck->isChecked() || section.allKeys || !row.advanced || row.now.inFile;
			for (int w = 0; w < m_filterWords.size(); ++w)
			{
				show = show && (row.key + " " + row.help).contains(m_filterWords[w], Qt::CaseInsensitive);
			}
			row.host->setVisible(show);
			shown += show ? 1 : 0;
		}
		hits[section.tab] += shown;

		const int waiting = section.rows.size() - shown;
		const bool open = filtering || section.open;
		section.header->setText(QChar(open ? 0x25BE : 0x25B8) + QString("  ") + section.title);
		section.body->setVisible(open);
		section.more->setText(waiting == 1 ? tr("1 more advanced key") : tr("%1 more advanced keys").arg(waiting));
		section.more->setVisible(!filtering && waiting > 0);
		section.host->setVisible(!filtering || shown > 0);
	}

	int first = -1;
	for (int t = m_tabs.size() - 1; t >= 0; --t)
	{
		if (hits[t] > 0)
		{
			first = t;
		}
	}
	const int current = m_ui->tabs->currentIndex();
	if (first >= 0 && current >= 0 && hits[current] == 0)
	{
		m_ui->tabs->setTabEnabled(first, true);
		m_ui->tabs->setCurrentIndex(first);
	}
	for (int t = 0; t < m_tabs.size(); ++t)
	{
		m_ui->tabs->setTabEnabled(t, hits[t] > 0 || first < 0);
	}
	if (first < 0)
	{
		m_ui->helpLabel->setText(coloured(tr("No key name or help text holds these words."), s_ink->missing));
	}
}

void WBQtWaterTuningPanel::showCounts()
{
	QVector<int> changed(m_tabs.size(), 0);
	QVector<int> missing(m_tabs.size(), 0);
	for (int s = 0; s < m_sections.size(); ++s)
	{
		Section &section = m_sections[s];
		const int total = section.rows.size();
		int here = 0;
		for (int i = 0; i < total; ++i)
		{
			const Row &row = m_rows[section.rows[i]];
			here += differs(row) ? 1 : 0;
			missing[section.tab] += row.now.inFile ? 0 : 1;
		}
		changed[section.tab] += here;
		section.count->setText((here > 0 ? coloured(tr("%1 changed").arg(here), s_ink->amber) + ", " : QString()) +
			coloured(total == 1 ? tr("1 key") : tr("%1 keys").arg(total), s_ink->missing));
	}
	for (int t = 0; t < m_tabs.size(); ++t)
	{
		const QString gap = "&nbsp;&nbsp; ";
		m_tabs[t].heading->setText(
			QString("<span style=\"font-size:16px; font-weight:600; color:%1\">%2</span>").arg(QLatin1String(s_ink->strong), m_tabs[t].title) +
			gap + coloured("map.ini, " + m_tabs[t].block, s_ink->missing) +
			(changed[t] > 0 ? gap + coloured(tr("%1 changed").arg(changed[t]), s_ink->amber) : QString()) +
			gap + coloured(tr("%1 not in map.ini").arg(missing[t]), s_ink->missing));
	}
}

void WBQtWaterTuningPanel::showHelp(int r)
{
	m_helpRow = r;
	if (r < 0)
	{
		m_ui->helpLabel->setText(coloured(tr("Point at a key to see what it does."), s_ink->missing));
		return;
	}
	const Row &row = m_rows[r];
	const QString dot = " &middot; ";
	const bool unset = row.kind == WBQT_WATER_COLOR && row.base.value[0] < 0.0f;
	QString facts = unset ? tr("Not in %1").arg(sourceOf(row.block)) :
		sourceOf(row.block) + " " + formatValue(row, row.base).toHtmlEscaped();
	if (row.kind == WBQT_WATER_FLOAT)
	{
		facts += dot + tr("slider %1 to %2").arg(row.lo).arg(row.hi);
	}
	facts += dot + (row.now.inFile ? tr("set for this map") : tr("not set for this map"));
	m_ui->helpLabel->setText(QString("<b style=\"color:%1\">%2</b><br>%3<br>%4")
		.arg(QLatin1String(s_ink->strong), row.key, row.help.toHtmlEscaped(), coloured(facts, s_ink->missing)));
}

// Writes the name with its tab's prefix dimmed, a break where it is too long for its column and the filter's words marked.
void WBQtWaterTuningPanel::showName(const Row &row)
{
	const QString &key = row.key;
	int prefix = 0;
	for (int i = 0; m_filterWords.isEmpty() && i < (int)(sizeof(kPrefixes) / sizeof(kPrefixes[0])); ++i)
	{
		const QString start = QLatin1String(kPrefixes[i]);
		if (key.startsWith(start) && key != start)
		{
			prefix = start.size();
		}
	}

	// Measured as bold, so the name keeps its lines when the value changes.
	QFont font = row.name->font();
	const int lead = QFontMetrics(font).horizontalAdvance(key.left(prefix));
	font.setBold(true);
	const QFontMetrics metrics(font);
	int cut = key.size();
	if (lead + metrics.horizontalAdvance(key.mid(prefix)) > kNameWidth)
	{
		cut = prefix;
		for (int i = prefix + 1; i < key.size(); ++i)
		{
			if (key[i].isUpper() && key[i - 1].isLower() && lead + metrics.horizontalAdvance(key.mid(prefix, i - prefix)) <= kNameWidth)
			{
				cut = i;
			}
		}
	}

	const bool changed = differs(row);
	const QString style = changed ? QString("<b style=\"color:%1\">").arg(QLatin1String(s_ink->strong)) + "%1</b>" :
		row.now.inFile ? QString("<span style=\"color:%1\">").arg(QLatin1String(s_ink->text)) + "%1</span>" :
		QString("<i style=\"color:%1\">").arg(QLatin1String(s_ink->missing)) + "%1</i>";
	QString parts[2] = { key.mid(prefix, cut - prefix), key.mid(cut) };
	if (!m_filterWords.isEmpty())
	{
		QStringList words;
		for (int w = 0; w < m_filterWords.size(); ++w)
		{
			words << QRegularExpression::escape(m_filterWords[w]);
		}
		const QRegularExpression found("(" + words.join("|") + ")", QRegularExpression::CaseInsensitiveOption);
		const QString mark = QString("<span style=\"background-color:%1\">\\1</span>").arg(QLatin1String(s_ink->mark));
		parts[0].replace(found, mark);
		parts[1].replace(found, mark);
	}
	QString text = coloured(key.left(prefix), changed ? s_ink->amberDim : s_ink->dim) + style.arg(parts[0]);
	if (cut < key.size())
	{
		text += "<br>" + style.arg(parts[1]);
	}
	row.name->setText(text);
}

// Brings a row into view, past the filter, its folded section and its advanced link.
void WBQtWaterTuningPanel::reveal(int r)
{
	const Row &row = m_rows[r];
	if (row.host->isHidden() && !m_filterWords.isEmpty())
	{
		m_ui->filterEdit->clear();
	}
	m_sections[row.section].open = true;
	arrange();
	if (row.host->isHidden())
	{
		m_sections[row.section].allKeys = true;
		arrange();
	}
	m_ui->tabs->setCurrentIndex(row.tab);
	m_tabs[row.tab].scroll->ensureWidgetVisible(row.host);
}

// Whether map.ini gives the key another value than it inherits.
bool WBQtWaterTuningPanel::differs(const Row &row) const
{
	if (!row.now.inFile)
	{
		return false;
	}
	if (row.kind == WBQT_WATER_TEXT || row.kind == WBQT_WATER_COLOR)
	{
		return (row.kind == WBQT_WATER_COLOR && row.base.value[0] < 0.0f) ||
			formatValue(row, row.now).compare(formatValue(row, row.base), Qt::CaseInsensitive) != 0;
	}
	return !sameValue(row.now.value[0], row.base.value[0]);
}

QString WBQtWaterTuningPanel::formatValue(const Row &row, const State &state) const
{
	switch (row.kind)
	{
		case WBQT_WATER_BOOL:
			return (state.value[0] >= 0.5f) ? "Yes" : "No";
		case WBQT_WATER_COLOR:
			return QString("R:%1 G:%2 B:%3")
				.arg(qBound(0, qRound(shownChannel(row.key, state.value, 0)), 255))
				.arg(qBound(0, qRound(shownChannel(row.key, state.value, 1)), 255))
				.arg(qBound(0, qRound(shownChannel(row.key, state.value, 2)), 255));
		case WBQT_WATER_CHOICE:
			return row.combo->itemText(qRound(state.value[0]));
		case WBQT_WATER_TEXT:
			return state.text.isEmpty() ? QString("None") : state.text;
		default:
			return QString::number(state.value[0], 'g', 6);
	}
}

void WBQtWaterTuningPanel::setStatus(const QString &text)
{
	m_ui->statusLabel->setText(text);
}

// Put a row's value and whether map.ini sets it on its widgets.
void WBQtWaterTuningPanel::showRow(int r)
{
	const bool wasUpdating = m_updating;
	m_updating = true;

	Row &row = m_rows[r];
	const bool changed = differs(row);
	const char *ink = changed ? s_ink->amber : row.now.inFile ? s_ink->text : s_ink->missing;
	row.lead->setText(changed ? coloured(QChar(0x25CF), s_ink->amber) :
		row.now.inFile ? QString() : coloured(QChar(0x25CB), s_ink->dim));
	showName(row);
	row.undo->setVisible(!row.past.isEmpty());
	if (!row.past.isEmpty())
	{
		row.undo->setToolTip(tr("Undo to %1").arg(row.past.last().inFile ? formatValue(row, row.past.last()) : sourceOf(row.block)));
	}
	row.reset->setVisible(row.now.inFile);

	switch (row.kind)
	{
		case WBQT_WATER_FLOAT:
		{
			// A loaded value keeps the decimals it was written with.
			row.spin[0]->setDecimals(qMax(decimalsOf(row.step), decimalsOf(row.now.value[0])));
			row.spin[0]->setValue(row.now.value[0]);
			row.slider[0]->setValue(qRound((row.now.value[0] - row.lo) / row.step));
			row.slider[0]->setTick(qRound((row.base.value[0] - row.lo) / row.step));
			tint(row.spin[0]->findChild<QLineEdit *>(), ink);
			break;
		}
		case WBQT_WATER_BOOL:
		{
			row.check->setChecked(row.now.value[0] >= 0.5f);
			row.check->setText(formatValue(row, row.now));
			tint(row.check, ink);
			break;
		}
		case WBQT_WATER_COLOR:
		{
			// A colour map.ini leaves out fades into the window.
			const QColor window = qApp->palette().color(QPalette::Window);
			const int back[3] = { window.red(), window.green(), window.blue() };
			const float share = row.now.inFile ? 1.0f : 0.45f;
			int face[3];
			for (int c = 0; c < 3; ++c)
			{
				const float value = shownChannel(row.key, row.now.value, c);
				face[c] = qBound(0, qRound(value * share + back[c] * (1.0f - share)), 255);
				row.spin[c]->setValue(value);
				row.slider[c]->setValue(qRound(value));
				row.slider[c]->setTick(qRound(shownChannel(row.key, row.base.value, c)));
			}
			row.swatch->setText(formatValue(row, row.now));
			row.swatch->setStyleSheet(QString("background: rgb(%1, %2, %3); color: %4; text-align: left; padding: 2px 6px;")
				.arg(face[0]).arg(face[1]).arg(face[2]).arg(qGray(face[0], face[1], face[2]) > 140 ? "#000000" : "#ffffff"));
			break;
		}
		case WBQT_WATER_CHOICE:
		{
			row.combo->setCurrentIndex(qRound(row.now.value[0]));
			break;
		}
		case WBQT_WATER_TEXT:
		{
			// The value is the selected entry, so the list and the arrow keys start from it.
			const QString text = formatValue(row, row.now);
			const int item = row.combo->findText(text, Qt::MatchFixedString);
			if (item < 0)
			{
				row.combo->addItem(text);
				row.combo->setCurrentIndex(row.combo->count() - 1);
			}
			else
			{
				row.combo->setItemText(item, text);
				row.combo->setCurrentIndex(item);
			}
			tint(row.combo->lineEdit(), ink);
			break;
		}
	}
	if (m_helpRow == r)
	{
		showHelp(r);
	}

	m_updating = wasUpdating;
}

void WBQtWaterTuningPanel::loadBase(Row &row)
{
	if (row.kind == WBQT_WATER_TEXT)
	{
		char buf[256];
		WBQtWaterTuning_GetBaseText(row.index, buf, sizeof(buf));
		row.base.text = QString::fromLocal8Bit(buf);
		return;
	}
	WBQtWaterTuning_GetBase(row.index, row.base.value);
}

WBQtWaterTuningPanel::State WBQtWaterTuningPanel::readState(const Row &row, const QString &raw) const
{
	State state = row.base;
	if (raw.isNull())
	{
		return state;
	}
	if (row.kind == WBQT_WATER_TEXT)
	{
		const QString word = firstWord(raw);
		if (!word.isEmpty())
		{
			state.text = word;
			state.inFile = true;
		}
		return state;
	}
	if (row.kind == WBQT_WATER_CHOICE)
	{
		const int choice = row.combo->findText(firstWord(raw), Qt::MatchFixedString);
		if (choice >= 0)
		{
			state.value[0] = (float)choice;
			state.inFile = true;
		}
		return state;
	}
	state.inFile = parseValue(row.kind, raw, state.value);
	if (state.inFile && row.key == "SnowBoxDimensions" &&
		!(state.value[0] >= 1.0f && state.value[0] < 2147483648.0f))
	{
		return row.base;
	}
	return state;
}

void WBQtWaterTuningPanel::pushLive(const Row &row)
{
	if (row.kind == WBQT_WATER_TEXT)
	{
		WBQtWaterTuning_SetLiveText(row.index, formatValue(row, row.now).toLocal8Bit().constData());
		return;
	}
	WBQtWaterTuning_SetLive(row.index, row.now.value);
}

// Show a change in the 3D view and queue it for map.ini. Changes that follow each other closely are one undo step.
void WBQtWaterTuningPanel::changeRow(int r, const State &state, bool undoable)
{
	Row &row = m_rows[r];
	if (undoable)
	{
		if (!row.bursting)
		{
			row.past.append(row.settled);
			m_journal.append(r);
			row.bursting = true;
		}
		m_settleTimer->start();
	}
	row.now = state;
	showRow(r);
	pushLive(row);
	updateWaterAvailability();
	showCounts();

	m_pending[row.key] = row.now.inFile ? formatValue(row, row.now) : QString();
	onSaveWhileChangingToggled(m_ui->saveWhileChangingCheck->isChecked());
}

// Ends the running undo steps.
void WBQtWaterTuningPanel::settle()
{
	m_settleTimer->stop();
	for (int r = 0; r < m_rows.size(); ++r)
	{
		Row &row = m_rows[r];
		if (!row.bursting)
		{
			continue;
		}
		row.bursting = false;
		row.settled = row.now;

		// A run of changes that ends where it began leaves nothing to undo.
		if (row.past.last() == row.now)
		{
			row.past.removeLast();
			m_journal.remove(m_journal.lastIndexOf(r));
			showRow(r);
		}
	}
}

void WBQtWaterTuningPanel::undoRow(int r)
{
	settle();
	Row &row = m_rows[r];
	if (row.past.isEmpty())
	{
		return;
	}
	row.settled = row.past.last();
	row.past.removeLast();
	m_journal.remove(m_journal.lastIndexOf(r));
	changeRow(r, row.settled, false);
}

void WBQtWaterTuningPanel::forgetHistory(int r)
{
	m_rows[r].past.clear();
	m_journal.removeAll(r);
}

void WBQtWaterTuningPanel::openOn(const QString &iniPath)
{
	flush();
	settle();
	if (iniPath != m_path)
	{
		m_pending.clear();
		for (int r = 0; r < m_rows.size(); ++r)
		{
			forgetHistory(r);
		}
	}
	m_path = iniPath;
	reseed();
	if (m_pending.isEmpty())
	{
		setStatus(QDir::toNativeSeparators(m_path));
	}
}

void WBQtWaterTuningPanel::reseed()
{
	settle();
	QString text;
	QFile file(m_path);
	if (!m_path.isEmpty() && file.open(QIODevice::ReadOnly))
	{
		text = QString::fromLatin1(file.readAll());
		file.close();
	}

	QMap<QString, QString> bodies;
	for (int r = 0; r < m_rows.size(); ++r)
	{
		const QString &name = m_rows[r].block;
		if (!bodies.contains(name))
		{
			const Block block = findBlock(text, name);
			bodies[name] = block.found ? text.mid(block.bodyStart, block.bodyEnd - block.bodyStart) : QString();
		}
	}

	// Unsaved edits win over the file, and stay queued.
	for (int r = 0; r < m_rows.size(); ++r)
	{
		Row &row = m_rows[r];
		loadBase(row);
		row.now = readState(row, m_pending.contains(row.key) ? m_pending.value(row.key) : readValue(bodies.value(row.block), row.key));
		if (!(row.now == row.settled))
		{
			forgetHistory(r);
		}
		row.settled = row.now;
		showRow(r);
		pushLive(row);
	}
	updateWaterAvailability();
	arrange();
	showCounts();
	onSaveWhileChangingToggled(m_ui->saveWhileChangingCheck->isChecked());
}

bool WBQtWaterTuningPanel::flush(bool manual)
{
	m_saveTimer->stop();
	if (!manual && !m_ui->saveWhileChangingCheck->isChecked())
	{
		return true;
	}
	if (m_pending.isEmpty() || m_path.isEmpty())
	{
		m_pending.clear();
		m_ui->saveButton->setEnabled(false);
		return true;
	}

	const QByteArray localPath = m_path.toLocal8Bit();
	if (WBQtMapIniEditor_HasUnsavedChanges(localPath.constData()))
	{
		setStatus(tr("Not saved: map.ini has unsaved edits in the map.ini editor."));
		return false;
	}

	QString text;
	QFile file(m_path);
	if (file.exists())
	{
		if (!file.open(QIODevice::ReadOnly))
		{
			setStatus(tr("Not saved: could not read %1.").arg(QDir::toNativeSeparators(m_path)));
			return false;
		}
		text = QString::fromLatin1(file.readAll());
		file.close();
	}
	const QString nl = (text.isEmpty() || text.contains("\r\n")) ? "\r\n" : "\n";

	QMap<QString, QMap<QString, QString> > byBlock;
	for (int r = 0; r < m_rows.size(); ++r)
	{
		const Row &row = m_rows[r];
		if (m_pending.contains(row.key))
		{
			byBlock[row.block][row.key] = m_pending.value(row.key);
		}
	}

	bool edited = false;
	QMap<QString, QMap<QString, QString> >::const_iterator it;
	for (it = byBlock.constBegin(); it != byBlock.constEnd(); ++it)
	{
		if (editBlock(text, it.key(), it.value(), nl))
		{
			edited = true;
		}
	}
	if (!edited)
	{
		m_pending.clear();
		m_ui->saveButton->setEnabled(false);
		setStatus(QDir::toNativeSeparators(m_path));
		return true;
	}

	if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
	{
		setStatus(tr("Not saved: could not write %1.").arg(QDir::toNativeSeparators(m_path)));
		return false;
	}
	file.write(text.toLatin1());
	file.close();

	m_pending.clear();
	m_ui->saveButton->setEnabled(false);
	WBQtWaterTuning_NoteSaved();
	WBQtMapIniEditor_ReloadIfOpen(localPath.constData());
	setStatus(tr("Saved to %1.").arg(QDir::toNativeSeparators(m_path)));
	return true;
}

void WBQtWaterTuningPanel::mapChanged()
{
	flush();
	m_pending.clear();
	m_ui->saveButton->setEnabled(false);
	m_path.clear();
	hide();
}

bool WBQtWaterTuningPanel::event(QEvent *event)
{
	if (m_styled && (event->type() == QEvent::ApplicationPaletteChange || event->type() == QEvent::PaletteChange))
	{
		applyStyle();
	}
	return QWidget::event(event);
}

void WBQtWaterTuningPanel::hideEvent(QHideEvent *event)
{
	flush();
	QWidget::hideEvent(event);
}

bool WBQtWaterTuningPanel::eventFilter(QObject *watched, QEvent *event)
{
	const bool row = watched->objectName() == "row";
	if (row && event->type() == QEvent::Enter)
	{
		showHelp(watched->property("row").toInt());
	}
	// The wheel scrolls the tab unless the control under it has focus.
	if (!row && event->type() == QEvent::Wheel && !static_cast<QWidget *>(watched)->hasFocus())
	{
		event->ignore();
		return true;
	}
	// Ctrl+Z undoes the last change, once the box has no typing of its own to undo.
	if (!row && event->type() == QEvent::ShortcutOverride && static_cast<QKeyEvent *>(event)->matches(QKeySequence::Undo))
	{
		const QLineEdit *edit = watched->findChild<QLineEdit *>();
		if (edit == NULL || !edit->isUndoAvailable())
		{
			return true;
		}
	}
	return QWidget::eventFilter(watched, event);
}

void WBQtWaterTuningPanel::onSpinChanged(double value)
{
	if (m_updating)
	{
		return;
	}
	const int r = sender()->property("row").toInt();
	const Row &row = m_rows[r];
	State state = row.now;
	if (row.kind == WBQT_WATER_COLOR)
	{
		for (int c = 0; c < 3; ++c)
		{
			state.value[c] = shownChannel(row.key, row.now.value, c);
		}
	}
	state.value[sender()->property("channel").toInt()] = (float)value;
	state.inFile = true;
	changeRow(r, state);
}

void WBQtWaterTuningPanel::onSliderChanged(int value)
{
	if (m_updating)
	{
		return;
	}
	const Row &row = m_rows[sender()->property("row").toInt()];
	row.spin[sender()->property("channel").toInt()]->setValue(
		qBound((double)row.lo, row.lo + value * (double)row.step, (double)row.hi));
}

void WBQtWaterTuningPanel::onColourClicked()
{
	const int r = sender()->property("row").toInt();
	const QString key = m_rows[r].key;
	State state = m_rows[r].now;
	const QColor initial(qBound(0, qRound(shownChannel(key, state.value, 0)), 255),
		qBound(0, qRound(shownChannel(key, state.value, 1)), 255),
		qBound(0, qRound(shownChannel(key, state.value, 2)), 255));
	const QColor colour = QColorDialog::getColor(initial, this, key);
	if (!colour.isValid())
	{
		return;
	}
	state.value[0] = (float)colour.red();
	state.value[1] = (float)colour.green();
	state.value[2] = (float)colour.blue();
	state.inFile = true;
	changeRow(r, state);
}

void WBQtWaterTuningPanel::updateWaterAvailability()
{
	bool enabled = true;
	bool additive = false;
	for (int r = 0; r < m_rows.size(); ++r)
	{
		if (m_rows[r].key == "IsWater")
		{
			enabled = m_rows[r].now.value[0] >= 0.5f;
		}
		if (m_rows[r].key == "AdditiveBlending")
		{
			additive = m_rows[r].now.value[0] >= 0.5f;
		}
	}
	enabled = enabled && !additive;
	m_waterNotice->setVisible(!enabled);
	m_waterNotice->setText(coloured(additive ? tr("AdditiveBlending uses the old water, so the ShaderWater keys are off.")
		: tr("IsWater is No, so the ShaderWater keys are off."), s_ink->amber));
	for (int r = 0; r < m_rows.size(); ++r)
	{
		Row &row = m_rows[r];
		if (row.block == "WaterTransparency" && row.key.startsWith("ShaderWater"))
		{
			row.host->setEnabled(enabled);
		}
	}
}

void WBQtWaterTuningPanel::onCheckToggled(bool on)
{
	if (m_updating)
	{
		return;
	}
	const int r = sender()->property("row").toInt();
	State state = m_rows[r].now;
	state.value[0] = on ? 1.0f : 0.0f;
	state.inFile = true;
	changeRow(r, state);
}

void WBQtWaterTuningPanel::onChoiceChosen(int choice)
{
	if (m_updating || choice < 0)
	{
		return;
	}
	const int r = sender()->property("row").toInt();
	State state = m_rows[r].now;
	state.value[0] = (float)choice;
	state.inFile = true;
	changeRow(r, state);
}

void WBQtWaterTuningPanel::onTextChosen()
{
	if (m_updating)
	{
		return;
	}
	const int r = sender()->property("row").toInt();
	const Row &row = m_rows[r];
	const QString text = firstWord(row.combo->currentText());
	// Leaving the box unchanged sets nothing, but picking the default from the list does.
	if (text.isEmpty() || (text == formatValue(row, row.now) && (row.now.inFile || sender() != row.combo)))
	{
		return;
	}
	State state = row.now;
	state.text = text;
	state.inFile = true;
	changeRow(r, state);
}

// Take the key out of map.ini and return the row to the inherited value.
void WBQtWaterTuningPanel::onResetClicked()
{
	const int r = sender()->property("row").toInt();
	const State base = m_rows[r].base;
	changeRow(r, base);
}

void WBQtWaterTuningPanel::onUndoClicked()
{
	undoRow(sender()->property("row").toInt());
}

void WBQtWaterTuningPanel::onUndoShortcut()
{
	settle();
	if (m_journal.isEmpty())
	{
		return;
	}
	const int r = m_journal.last();
	undoRow(r);
	reveal(r);
	setStatus(tr("Undid %1, now %2.").arg(m_rows[r].key, formatValue(m_rows[r], m_rows[r].now)));
}

void WBQtWaterTuningPanel::onSettleTimer()
{
	for (int r = 0; r < m_rows.size(); ++r)
	{
		for (int c = 0; c < 3; ++c)
		{
			if (m_rows[r].slider[c] != NULL && m_rows[r].slider[c]->isSliderDown())
			{
				m_settleTimer->start();
				return;
			}
		}
	}
	settle();
}

void WBQtWaterTuningPanel::onUnfoldClicked()
{
	const Row &row = m_rows[sender()->property("row").toInt()];
	const bool show = row.channels->isHidden();
	row.channels->setVisible(show);
	row.unfold->setText(QString("RGB ") + QChar(show ? 0x25B4 : 0x25BE));
}

void WBQtWaterTuningPanel::onSectionClicked()
{
	Section &section = m_sections[sender()->property("section").toInt()];
	section.open = !section.open;
	arrange();
}

void WBQtWaterTuningPanel::onMoreClicked()
{
	m_sections[sender()->property("section").toInt()].allKeys = true;
	arrange();
}

// Each key a look changes is an undo step of its own.
void WBQtWaterTuningPanel::onPresetClicked()
{
	const Preset &preset = kPresets[sender()->property("preset").toInt()];
	settle();
	for (int r = 0; r < m_rows.size(); ++r)
	{
		const Row &row = m_rows[r];
		State state = row.now;
		const bool deep = row.key == "ShaderWaterDeepColor";
		if (deep || row.key == "ShaderWaterShallowColor")
		{
			memcpy(state.value, deep ? preset.deep : preset.shallow, sizeof(state.value));
			state.inFile = true;
		}
		for (int k = 0; k < kPresetKeyCount; ++k)
		{
			if (row.key == QLatin1String(kPresetKeys[k]) && !sameValue(state.value[0], preset.values[k]))
			{
				state.value[0] = preset.values[k];
				state.inFile = true;
			}
		}
		if (!(state == row.now))
		{
			changeRow(r, state);
		}
	}
	settle();

	// An advanced key the look changed comes into view.
	arrange();
	setStatus(tr("Set the %1 look. Undo steps back through its keys.").arg(QLatin1String(preset.title)));
}

void WBQtWaterTuningPanel::onFilterChanged(const QString &text)
{
	m_filterWords = text.split(QRegularExpression("\\s+"), QString::SkipEmptyParts);
	for (int r = 0; r < m_rows.size(); ++r)
	{
		showName(m_rows[r]);
	}
	showHelp(-1);
	arrange();
}

void WBQtWaterTuningPanel::onFilterShortcut()
{
	m_ui->filterEdit->setFocus();
	m_ui->filterEdit->selectAll();
}

void WBQtWaterTuningPanel::onAdvancedToggled(bool on)
{
	// Off also folds the sections that were unfolded by their link.
	for (int s = 0; s < m_sections.size() && !on; ++s)
	{
		m_sections[s].allKeys = false;
	}
	arrange();
}

void WBQtWaterTuningPanel::onSaveClicked()
{
	flush(true);
}

void WBQtWaterTuningPanel::onSaveWhileChangingToggled(bool on)
{
	m_saveTimer->stop();
	m_ui->saveButton->setEnabled(!m_pending.isEmpty());
	if (!m_pending.isEmpty())
	{
		setStatus(tr("Unsaved tuning changes."));
		if (on)
		{
			m_saveTimer->start(kSaveDelayMs);
		}
	}
}

void WBQtWaterTuningPanel::onSaveTimer()
{
	if (!flush() && isVisible())
	{
		m_saveTimer->start(kSaveRetryMs);
	}
}

// --- Open / map change / refresh hooks (the Qt side of WBQtWaterTuningBridge.h) ---------------

extern "C" void WBQtWaterTuning_Open(void *frameHwnd, const char *iniPath)
{
	if (frameHwnd == NULL || iniPath == NULL)
	{
		return;
	}
	if (s_owner == NULL)
	{
		s_owner = WBQt_CreateOwnerBridgeWidget(frameHwnd);
	}
	WBQtWaterTuningPanel *panel = WBQtWaterTuningPanel::instance();
	if (panel == NULL)
	{
		panel = new WBQtWaterTuningPanel(s_owner);
	}
	panel->openOn(QString::fromLocal8Bit(iniPath));
	// Show WITHOUT activating (== the MFC SW_SHOWNA) so the viewport keeps focus.
	panel->setAttribute(Qt::WA_ShowWithoutActivating);
	panel->show();
	panel->raise();
}

extern "C" void WBQtWaterTuning_MapChanged(void)
{
	WBQtWaterTuningPanel *panel = WBQtWaterTuningPanel::instance();
	if (panel != NULL)
	{
		panel->mapChanged();
	}
}

extern "C" void WBQtWaterTuning_PushRefresh(void)
{
	WBQtWaterTuningPanel *panel = WBQtWaterTuningPanel::instance();
	if (panel != NULL && panel->isVisible())
	{
		panel->flush();
		panel->reseed();
	}
}
