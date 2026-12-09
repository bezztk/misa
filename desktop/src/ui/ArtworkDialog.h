#pragma once

#include "../models/Artwork.h"

class ApiClient;
class QWidget;

bool showArtworkDialog(QWidget *parent, ApiClient &apiClient, int id = 0,
                       const Artwork &artwork = {}, const QString &filename = {});
