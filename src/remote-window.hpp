#pragma once
#include "remote-server.hpp"
#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QPushButton>
#include <QTimer>

class QrView;
class Switch;

/* Jendela kecil untuk menyambungkan HP: sakelar, kode QR, alamat, dan PIN. */
class RemoteWindow : public QDialog {
	Q_OBJECT
public:
	RemoteWindow(QWidget *parent, RemoteServer &server);
	void open() override;
	void applyStyle(); /* tema OBS berubah */

protected:
	void hideEvent(QHideEvent *e) override;

private:
	void showState();
	void fillNetworks();

	RemoteServer &server;
	Switch *power;
	QrView *qr;
	QLabel *status, *address, *pin;
	QComboBox *networkBox;
	QPushButton *renewButton;
	QWidget *details;
	QTimer ticker;
	bool filling = false;
	bool picked = false; /* pengguna memilih jaringan sendiri */
};
