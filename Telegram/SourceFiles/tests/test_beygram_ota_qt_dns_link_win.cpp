/*
This file is part of BeyGram Desktop, a fork of Telegram Desktop.
See LICENSE and LEGAL for licensing information.
*/
#include <QtCore/QCoreApplication>
#include <QtNetwork/QDnsLookup>

int main(int argc, char **argv) {
	QCoreApplication app(argc, argv);
	QDnsLookup lookup;
	const auto name = QStringLiteral("beygram-ota.invalid");
	lookup.setName(name);
	lookup.setType(QDnsLookup::A);
	// Merely instantiate the real client. This must link the DNS backend, but
	// never calls lookup(), opens a socket, or performs a real DNS request.
	return (lookup.name() == name && lookup.type() == QDnsLookup::A) ? 0 : 1;
}
