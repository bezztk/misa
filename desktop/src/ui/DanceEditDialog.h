#pragma once

#include "../models/Dance.h"

class ApiClient;
class QWidget;

std::optional<DanceFields> showDanceEditDialog(QWidget *parent, ApiClient &apiClient, int entityId,
                                               const DanceFields &fields,
                                               const std::vector<DanceMasteryLevel> &levels);
