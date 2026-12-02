#pragma once
#include "local_endpoint.h"
#include "project_access.h"
#include <QJsonObject>
namespace exagent::teams {
struct LocalAssignmentContext {
    LocalEndpoint endpoint;
    EndpointAssignment assignment;
    ExecutionSnapshot execution;
    AccessDecision access;
    QString projectId, workspaceId, capability;
};
// 一次选择一条任职与一项项目授权，禁止跨团队/跨任职聚合权限。
bool resolveLocalAssignment(const QJsonObject &directory, const QString &assignmentId, const QString &grantId,
                            const QString &workspaceId, const QString &capability, const AccessLimits &,
                            LocalAssignmentContext *, QString *error);
} // namespace exagent::teams
