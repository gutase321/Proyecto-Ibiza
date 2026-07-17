#pragma once

#include <Arduino.h>
#include <DNSServer.h>
#include <WebServer.h>
#include <atomic>

class ConnectivityManager {
public:
    ConnectivityManager();
    void begin();
    void update();
    bool connected() const;
    bool initialConnectionAttemptResolved() const;
    bool portalActive() const;
    const char *portalSsid() const;
    const char *portalPassword() const;

private:
    void loadCredentials();
    void connectNow();
    void startPortal();
    void stopPortal();
    void configureRoutes();

    DNSServer dns_;
    WebServer server_;
    String ssid_;
    String password_;
    String apSsid_;
    String apPassword_;
    bool routesConfigured_;
    std::atomic_bool portalActive_;
    bool wasConnected_;
    bool connectionAttemptActive_;
    bool credentialsSubmitted_;
    uint32_t connectionStartedAt_;
    uint32_t nextReconnectAt_;
    uint32_t reconnectDelayMs_;
    uint32_t portalStartedAt_;
    uint32_t nextPortalAllowedAt_;
    uint32_t portalStopAt_;
    uint32_t offlineSince_;
};
