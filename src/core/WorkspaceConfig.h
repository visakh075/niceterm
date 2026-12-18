#ifndef NICETERM_WORKSPACECONFIG_H
#define NICETERM_WORKSPACECONFIG_H

#include "SessionConfig.h"
#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QUuid>
#include <Qt>

namespace NiceTerm {

struct WorkspaceNode {
    QString type = "pane"; // "pane" or "split"
    SessionConfig session;
    bool isActive = false;

    Qt::Orientation orientation = Qt::Horizontal;
    QList<int> sizes;
    QList<WorkspaceNode> children;

    QJsonObject toJson(bool encryptSecrets = true) const {
        QJsonObject obj;
        obj["type"] = type;
        if (type == "split") {
            obj["orientation"] = (orientation == Qt::Vertical) ? "vertical" : "horizontal";
            QJsonArray sizesArr;
            for (int sz : sizes) {
                sizesArr.append(sz);
            }
            obj["sizes"] = sizesArr;
            QJsonArray childArr;
            for (const auto& c : children) {
                childArr.append(c.toJson(encryptSecrets));
            }
            obj["children"] = childArr;
        } else {
            obj["isActive"] = isActive;
            obj["session"] = session.toJson(encryptSecrets);
        }
        return obj;
    }

    static WorkspaceNode fromJson(const QJsonObject& obj) {
        WorkspaceNode node;
        node.type = obj.value("type").toString("pane");
        if (node.type == "split") {
            QString orient = obj.value("orientation").toString("horizontal");
            node.orientation = (orient.compare("vertical", Qt::CaseInsensitive) == 0)
                ? Qt::Vertical
                : Qt::Horizontal;
            for (const auto& v : obj.value("sizes").toArray()) {
                node.sizes.append(v.toInt());
            }
            for (const auto& c : obj.value("children").toArray()) {
                if (c.isObject()) {
                    node.children.append(WorkspaceNode::fromJson(c.toObject()));
                }
            }
        } else {
            node.isActive = obj.value("isActive").toBool(false);
            if (obj.contains("session") && obj.value("session").isObject()) {
                node.session = SessionConfig::fromJson(obj.value("session").toObject());
            }
        }
        return node;
    }
};

struct WorkspaceTab {
    QString title = "Session";
    QString customTitle;
    int tilingMethod = 0;
    WorkspaceNode root;

    QJsonObject toJson(bool encryptSecrets = true) const {
        QJsonObject obj;
        obj["title"] = title;
        if (!customTitle.isEmpty()) {
            obj["customTitle"] = customTitle;
        }
        obj["tilingMethod"] = tilingMethod;
        obj["root"] = root.toJson(encryptSecrets);
        return obj;
    }

    static WorkspaceTab fromJson(const QJsonObject& obj) {
        WorkspaceTab tab;
        tab.title = obj.value("title").toString("Session");
        tab.customTitle = obj.value("customTitle").toString();
        tab.tilingMethod = obj.value("tilingMethod").toInt(0);
        if (obj.contains("root") && obj.value("root").isObject()) {
            tab.root = WorkspaceNode::fromJson(obj.value("root").toObject());
        }
        return tab;
    }
};

struct WorkspaceConfig {
    QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    QString name = "Workspace";
    QString updatedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    int activeTabIndex = 0;
    QList<WorkspaceTab> tabs;

    int totalPaneCount() const {
        int count = 0;
        std::function<void(const WorkspaceNode&)> walk = [&](const WorkspaceNode& n) {
            if (n.type == "split") {
                for (const auto& c : n.children) walk(c);
            } else {
                ++count;
            }
        };
        for (const auto& t : tabs) walk(t.root);
        return count;
    }

    QJsonObject toJson(bool encryptSecrets = true) const {
        QJsonObject obj;
        obj["id"] = id;
        obj["name"] = name;
        obj["updatedAt"] = updatedAt;
        obj["activeTabIndex"] = activeTabIndex;
        QJsonArray tabsArr;
        for (const auto& t : tabs) {
            tabsArr.append(t.toJson(encryptSecrets));
        }
        obj["tabs"] = tabsArr;
        return obj;
    }

    static WorkspaceConfig fromJson(const QJsonObject& obj) {
        WorkspaceConfig ws;
        if (obj.contains("id")) ws.id = obj.value("id").toString();
        if (obj.contains("name")) ws.name = obj.value("name").toString("Workspace");
        if (obj.contains("updatedAt")) ws.updatedAt = obj.value("updatedAt").toString();
        ws.activeTabIndex = obj.value("activeTabIndex").toInt(0);
        for (const auto& t : obj.value("tabs").toArray()) {
            if (t.isObject()) {
                ws.tabs.append(WorkspaceTab::fromJson(t.toObject()));
            }
        }
        return ws;
    }
};

} // namespace NiceTerm

#endif // NICETERM_WORKSPACECONFIG_H
