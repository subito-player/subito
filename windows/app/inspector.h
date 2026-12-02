#pragma once

#include <QWidget>
#include <functional>

class AppModel;
class EditField;
class QLabel;
class QPushButton;
class QRadioButton;
struct Texts;

// A logo or slot picked in the button row; "Saved for" is where the next change goes.
class PictureInspector : public QWidget
{
public:
    // choose: the file picker for that picture.
    PictureInspector(AppModel *model, QWidget *keys, std::function<void(int)> choose, QWidget *parent);

    EditField *nameField() const { return m_name; }
    void refresh(const Texts &s, int number);

private:
    AppModel *m_model;
    std::function<void(int)> m_choose;
    int m_number = 1;
    QLabel *m_title = nullptr;
    QLabel *m_tag = nullptr;
    QLabel *m_savedForLabel = nullptr;
    QRadioButton *m_thisConcert = nullptr;
    QRadioButton *m_everyConcert = nullptr;
    QLabel *m_onlyEvery = nullptr;
    QLabel *m_nameLabel = nullptr;
    EditField *m_name = nullptr;
    QLabel *m_fileLabel = nullptr;
    QLabel *m_file = nullptr;
    QPushButton *m_chooseButton = nullptr;
    QLabel *m_keyLabel = nullptr;
    QLabel *m_key = nullptr;
    QPushButton *m_backToDefault = nullptr;
    QPushButton *m_empty = nullptr;
};
