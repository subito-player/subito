#include "mcpserver.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>

const QStringList MCPServer::protocolVersions = {"2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05"};

// A whole number prints without a fraction, any other in 17 digits, as JSONSerialization prints it.
static json::Out identifier(const QJsonValue &id)
{
    if (id.isString())
        return json::Out::of(id.toString());
    // toInteger falls back to its default unless the number is whole and fits; two defaults tell.
    const qint64 whole = id.toInteger(0);
    return whole == id.toInteger(1) ? json::Out::of(whole) : json::Out::of(id.toDouble());
}

static QString reply(const json::Out &id, json::Out result)
{
    json::Out message = json::Out::object();
    message.set("jsonrpc", json::Out::of("2.0"));
    message.set("id", id);
    message.set("result", std::move(result));
    return json::compact(message);
}

static QString reply(const json::Out &id, int code, const QString &text)
{
    json::Out error = json::Out::object();
    error.set("code", json::Out::of(qint64(code)));
    error.set("message", json::Out::of(text));
    json::Out message = json::Out::object();
    message.set("jsonrpc", json::Out::of("2.0"));
    message.set("id", id);
    message.set("error", error);
    return json::compact(message);
}

// One JSON value, a bare number or string too: QJsonDocument only reads arrays and objects.
static std::optional<QJsonValue> parse(const QString &line)
{
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(('[' + line + ']').toUtf8(), &error);
    if (error.error != QJsonParseError::NoError || document.array().size() != 1)
        return std::nullopt;
    return document.array().first();
}

std::optional<QString> MCPServer::handle(const QString &line) const
{
    if (std::all_of(line.begin(), line.end(), [](QChar c) { return c.isSpace(); }))
        return std::nullopt;
    const std::optional<QJsonValue> message = parse(line);
    if (!message)
        return reply(json::Out(), -32700, QStringLiteral("Parse error"));
    if (!message->isObject())
        return reply(json::Out(), -32600, QStringLiteral("Invalid request"));
    const QJsonObject request = message->toObject();
    if (!request.contains(QLatin1String("id")))
        return std::nullopt;
    const QJsonValue rawID = request.value(QLatin1String("id"));
    // JSON true and false are no ids, nor are null, arrays and objects.
    const json::Out id = rawID.isString() || rawID.isDouble() ? identifier(rawID) : json::Out();
    const QJsonValue method = request.value(QLatin1String("method"));
    if (id.type == json::Out::Type::null || request.value(QLatin1String("jsonrpc")) != QJsonValue("2.0") ||
        !method.isString())
        return reply(id, -32600, QStringLiteral("Invalid request"));
    const QJsonObject params = request.value(QLatin1String("params")).toObject();
    const QString name = method.toString();
    if (name == QLatin1String("initialize")) {
        const QString requested = params.value(QLatin1String("protocolVersion")).toString();
        json::Out capabilities = json::Out::object();
        capabilities.set("tools", json::Out::object());
        json::Out server = json::Out::object();
        server.set("name", json::Out::of(this->name.toLower()));
        server.set("version", json::Out::of(version));
        json::Out result = json::Out::object();
        result.set("protocolVersion",
                   json::Out::of(protocolVersions.contains(requested) ? requested : protocolVersions.first()));
        result.set("capabilities", capabilities);
        result.set("serverInfo", server);
        result.set("instructions", json::Out::of(instructions()));
        return reply(id, result);
    }
    if (name == QLatin1String("ping"))
        return reply(id, json::Out::object());
    if (name == QLatin1String("tools/list")) {
        json::Out result = json::Out::object();
        result.set("tools", tools());
        return reply(id, result);
    }
    if (name == QLatin1String("tools/call")) {
        const QString tool = params.value(QLatin1String("name")).toString();
        const auto raw = params.contains(QLatin1String("arguments"))
                             ? std::optional(params.value(QLatin1String("arguments")))
                             : std::nullopt;
        const auto outcome = call(tool, raw);
        if (!outcome)
            return reply(id, -32602, "Unknown tool: " + tool);
        json::Out content = json::Out::object();
        content.set("type", json::Out::of("text"));
        content.set("text", json::Out::of(outcome->first));
        json::Out result = json::Out::object();
        result.set("content", json::Out::array({content}));
        result.set("isError", json::Out::of(outcome->second));
        return reply(id, result);
    }
    return reply(id, -32601, "Method not found: " + name);
}

QString MCPServer::instructions() const
{
    return name + " plays movie and concert JSON files behind a live orchestra. Call show_file_format before writing "
                  "a show. Read an existing file with read_show before changing it, then send the whole file to "
                  "write_show: fields left out are lost. Paths are absolute or start with ~; inside a show they may "
                  "also be relative to its file. check_show reports problems and writes nothing.";
}

json::Out MCPServer::tools() const
{
    const auto text = [](const QString &value) { return json::Out::of(value); };
    json::Out path = json::Out::object();
    path.set("type", text("string"));
    path.set("description", text("Absolute path, or one starting with ~."));
    json::Out pathOnly = json::Out::object();
    pathOnly.set("type", text("object"));
    pathOnly.set("properties", json::Out::object().set("path", path));
    pathOnly.set("required", json::Out::array({text("path")}));
    json::Out show = json::Out::object();
    show.set("type", text("object"));
    show.set("description", text("The complete movie or concert."));
    json::Out pathAndShow = json::Out::object();
    pathAndShow.set("type", text("object"));
    pathAndShow.set("properties", json::Out::object().set("path", path).set("show", show));
    pathAndShow.set("required", json::Out::array({text("path"), text("show")}));
    json::Out none = json::Out::object();
    none.set("type", text("object"));
    none.set("properties", json::Out::object());
    const auto tool = [&](const char *toolName, const QString &description, const json::Out &schema) {
        json::Out entry = json::Out::object();
        entry.set("name", text(toolName));
        entry.set("description", text(description));
        entry.set("inputSchema", schema);
        return entry;
    };
    return json::Out::array({
        tool("show_file_format",
             "The " + name + " show file format (movie and concert JSON) as Markdown. Read it before writing a show.",
             none),
        tool("read_show",
             "Read a " + name +
                 " show: a .movie.json, a .concert.json or a clip folder. Returns JSON {\"path\", \"saved\", "
                 "\"show\"}, where show is the file as " +
                 name + " reads it. A clip folder returns its <folder>.movie.json; without one, the movie " + name +
                 " would generate from the NN_name.mp4 files, with saved false and path where it would be saved. "
                 "Refused when " +
                 name + " cannot load the show. Writes nothing.",
             pathOnly),
        tool("write_show",
             "Write a complete " + name +
                 " movie or concert file and return its check report (as check_show). path must end in .movie.json "
                 "or .concert.json (the suffix sets the type) and its folder must exist. show is the whole file as a "
                 "JSON object: fields left out are lost, so read_show a file before changing it. Paths inside the "
                 "show that are absolute or start with ~ are stored relative when they are inside the file's "
                 "folder, else absolute. A file it replaces goes to the trash first (the Trash on macOS, the Recycle "
                 "Bin on Windows), and the result says so: tell the user. Refused, with nothing written: an invalid "
                 "show (format, item types, a clip in a "
                 "concert, a movie in a movie, a movie file that is missing or does not load), because " +
                 name + " could not open it; and a file open in a running " + name +
                 ", because the app's next save would overwrite it: ask the user to close the show in " + name +
                 ", then retry.",
             pathAndShow),
        tool("check_show",
             "Check a " + name + " show like `" + name +
                 " --check`: a .movie.json, a .concert.json or a clip folder. Returns the JSON report: result ok, "
                 "warnings (still plays), blocked (a clip cannot play) or error (the show cannot be loaded), with "
                 "findings per cue such as missing or unplayable clips and timing mismatches. Writes nothing.",
             pathOnly),
    });
}
