#pragma once

class QAudioOutput;
class QFrame;
class QToolButton;

QFrame *attachVolumePopup(QToolButton &button, QAudioOutput &audio);
