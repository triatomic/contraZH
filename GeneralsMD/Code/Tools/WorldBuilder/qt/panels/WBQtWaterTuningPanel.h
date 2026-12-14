// WBQtWaterTuningPanel.h -- the modeless Water tuning window (File > Map.ini > Water tuning).
//
// Laid out like the key pages of the FX tuner (fx_tuner.py): one row per key of the bridge's table,
// in folding sections, on a tab per page. A change shows in the 3D view at once and is saved to
// the key's block of the map's map.ini. Only keys the map overrides are written; the rest keep
// following Water.ini, GameData.ini and Weather.ini.
#ifndef WB_QT_WATER_TUNING_PANEL_H
#define WB_QT_WATER_TUNING_PANEL_H

#include <QMap>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QHBoxLayout;
class QHideEvent;
class QLabel;
class QPushButton;
class QScrollArea;
class QTimer;
class QToolButton;
class QVBoxLayout;
class WBQtKeySlider;
class WBQtScrubSpinBox;

namespace Ui { class WBQtWaterTuningPanel; }	// generated from WBQtWaterTuningPanel.ui

class WBQtWaterTuningPanel : public QWidget
{
	Q_OBJECT

public:
	explicit WBQtWaterTuningPanel(QWidget *owner);
	virtual ~WBQtWaterTuningPanel();

	// Point the window at a map.ini and fill the rows from it.
	void openOn(const QString &iniPath);

	// Read map.ini again, then push every row to the 3D view.
	void reseed();

	// Write the pending changes. False when map.ini could not be written yet.
	bool flush(bool manual = false);

	// Map changes discard unsaved manual edits.
	void mapChanged();

	static WBQtWaterTuningPanel *instance() { return s_instance; }

protected:
	virtual bool event(QEvent *event);
	virtual void hideEvent(QHideEvent *event);
	virtual bool eventFilter(QObject *watched, QEvent *event);

private slots:
	void onSpinChanged(double value);
	void onSliderChanged(int value);
	void onColourClicked();
	void onCheckToggled(bool on);
	void onTextChosen();
	void onChoiceChosen(int choice);
	void onResetClicked();
	void onUndoClicked();
	void onUndoShortcut();
	void onSettleTimer();
	void onUnfoldClicked();
	void onSectionClicked();
	void onMoreClicked();
	void onPresetClicked();
	void onFilterChanged(const QString &text);
	void onFilterShortcut();
	void onAdvancedToggled(bool on);
	void onSaveClicked();
	void onSaveWhileChangingToggled(bool on);
	void onSaveTimer();

private:
	// What a row holds at one time.
	struct State
	{
		State();
		bool operator==(const State &other) const;

		float value[3];
		QString text;			// text rows
		bool inFile;			// map.ini sets this key
	};

	struct Row
	{
		Row();

		int index;				// the key's index in the bridge table
		int kind;				// WBQT_WATER_*
		int tab;
		int section;
		QString key;
		QString block;			// map.ini block the key is saved in
		QString help;
		float lo;				// the slider spans lo to hi
		float hi;
		float step;
		bool advanced;

		State now;
		State base;				// the Water.ini, GameData.ini or Weather.ini value
		State saved;			// what map.ini holds
		State settled;			// the value before the changes that are still running together
		QVector<State> past;	// undo steps, newest last
		bool bursting;

		QWidget *host;
		QLabel *lead;			// the dot
		QLabel *name;
		QCheckBox *check;		// bool rows
		QComboBox *combo;		// text rows, editable, and choice rows
		WBQtScrubSpinBox *spin[3];	// float rows use the first, colour rows one per channel
		WBQtKeySlider *slider[3];
		QPushButton *swatch;	// colour rows
		QToolButton *unfold;
		QWidget *channels;
		QToolButton *undo;
		QToolButton *reset;
	};

	struct Section
	{
		Section();

		QString title;
		int tab;
		QVector<int> rows;
		bool open;
		bool allKeys;			// the advanced keys were unfolded here
		QWidget *host;
		QPushButton *header;
		QLabel *count;
		QWidget *body;
		QPushButton *more;
	};

	struct Tab
	{
		Tab();

		QString title;
		QString block;
		QScrollArea *scroll;
		QVBoxLayout *sections;
		QLabel *heading;
	};

	void buildRows();
	int addTab(const QString &title, const QString &block, bool advanced);
	int addSection(int tab, const QString &title);
	void addRow(int section, int r);
	void addSlider(Row &row, int r, int channel, QHBoxLayout *line);
	void addPresets(QVBoxLayout *page);
	void applyStyle();
	void arrange();					// shows the rows the filter and the advanced switch call for
	void showCounts();
	void showHelp(int r);
	void showName(const Row &row);
	void reveal(int r);
	void updateWaterAvailability();
	void showRow(int r);
	void loadBase(Row &row);		// the Water.ini, GameData.ini or Weather.ini value
	State readState(const Row &row, const QString &raw) const;	// the state a map.ini value gives
	void pushLive(const Row &row);	// into the 3D view
	void changeRow(int r, const State &state, bool undoable = true);
	void settle();					// ends the running undo steps
	void undoRow(int r);
	void forgetHistory(int r);
	bool differs(const Row &row) const;	// from the inherited value
	QString formatValue(const Row &row, const State &state) const;
	void setStatus(const QString &text);

	Ui::WBQtWaterTuningPanel *m_ui;	// owns the static widget tree (WBQtWaterTuningPanel.ui)

	QVector<Row> m_rows;
	QVector<Section> m_sections;
	QVector<Tab> m_tabs;
	QVector<int> m_journal;		// rows in the order of their undo steps, newest last
	QStringList m_filterWords;
	QMap<QString, QString> m_pending;	// key -> text to write, a null string removes the key
	QString m_path;
	QTimer *m_saveTimer;
	QTimer *m_settleTimer;
	bool m_updating;
	bool m_styled;
	bool m_dark;
	int m_helpRow;
	QCheckBox *m_advancedCheck;
	QLabel *m_waterNotice;

	static WBQtWaterTuningPanel *s_instance;
};

#endif // WB_QT_WATER_TUNING_PANEL_H
