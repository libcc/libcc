#!/bin/bash
# =============================================================================
# FrameworkBuilder.sh
#
# 用途：挂在 Xcode 的 Run Script（Build Phase）里，位置必须在 Copy Files Phase
#       （把 framework / dylib 拷进 app bundle）之后，对本工程链接到的、仍以
#       “绝对路径”形式出现在 otool -L 里的第三方动态库做后处理：
#
#   1) 以 App 主可执行文件 + 已嵌入的 .framework/.dylib 为起点，递归收集所有
#      绝对路径依赖（含依赖的依赖）；
#   2) 把它们拷进 bundle 的 Frameworks 目录（普通 dylib 拷文件，framework 拷
#      整个 bundle，避免只拷二进制导致 Info.plist 丢失）；
#   3) 用 install_name_tool 把库自身 id 和所有引用方的引用统一改写成 @rpath/...；
#   4) 给被改动的二进制补上缺失的 LC_RPATH，保证 dyld 能找到搬进来的库；
#   5) 只对“被本脚本改动过／新拷贝进来”的产物重新 codesign
#      （identities / entitlements / --generate-entitlement-der 见下方配置），
#      避免重复签名互相覆盖、也避免签名失效。
#
# 不做的事：
#   * 不处理系统库（/usr/lib、/System、/Library/Apple、/usr/lib/swift）；
#   * 不给 App 主二进制签名（那是 Xcode Code Sign 阶段的工作）；
#   * 不 --deep 签名（会破坏上游签名）；
#   * 不依赖 bash 4 特性，兼容 macOS 自带 bash 3.2。
#
# ----------------------------- Xcode 配置说明 -----------------------------
# Build Phases -> + -> New Run Script Phase（拖到 Copy Files Phase 之后）
#
#   Shell            : /bin/bash
#   Script           : /bin/bash "$SRCROOT/Scripts/FrameworkBuilder.sh"
#                       （也可直接把本文件内容粘进脚本框）
#
#   Input Files      : 不强制。在 ENABLE_USER_SCRIPT_SANDBOXING=NO 时可留空
#                      （每次构建都跑，本脚本幂等，重复执行安全）。
#   Output Files     : 同上，可留空。若要消除 Xcode 的
#                      “will be run during every build” 提示，可加一条
#                      $(TARGET_BUILD_DIR)/$(WRAPPER_NAME)/$(FRAMEWORKS_FOLDER_PATH)
#
#   重要：本脚本需要读取工程目录之外的 .dylib（如 /opt/homebrew/lib），
#        因此请把 target 的 ENABLE_USER_SCRIPT_SANDBOXING 设为 NO；
#        若必须保持 YES，则要把每个源 dylib 加进 Input Files、并把上面那条
#        Frameworks 目录加进 Output Files，且把 “Based on dependency analysis”
#        勾选，否则沙箱会拦截读写。
#
#   建议：Build Settings -> Other Linker Flags 加 -headerpad_max_install_names，
#        给二进制预留改写 load command 的空间（install_name_tool -add_rpath 需要）。
#
#   日志：默认每个动作只打一行摘要（13 行以内），不会被 otool/codesign 刷屏；
#        排查问题时可给 Run Script 加 FB_VERBOSE=1 打开细节。
# =============================================================================

set -euo pipefail
set -o errtrace

readonly SCRIPT_LABEL="FrameworkBuilder"

# =============================== 可调参数 ===================================
# 依赖库的落地目录（相对产品根目录）。Xcode 会给出 Frameworks，兜底用 Frameworks。
DEST_SUBDIR="${FRAMEWORKS_FOLDER_PATH:-Frameworks}"

# 是否连已嵌入的 framework / dylib 一起做依赖修正（1=是，0=只处理主二进制）。
PROCESS_EMBEDDED="${FB_PROCESS_EMBEDDED:-1}"

# 依赖的 CPU 架构与当前 ARCHS 不兼容时：1=直接让构建失败，0=只警告并跳过。
STRICT_ARCH_CHECK="${FB_STRICT_ARCH_CHECK:-1}"

# 解析 @rpath/xxx 时的额外搜索目录（冒号分隔），用于兜底。
EXTRA_SEARCH_DIRS="${FB_EXTRA_SEARCH_DIRS:-/opt/homebrew/lib:/usr/local/lib}"

# 重签时附带的 entitlements 文件路径。留空 = 不附带。
# 注意：第三方 dylib 一般不应带 App 的 entitlements（会导致装不上），
#       仅当你有明确需求（如 macOS 上的特定权限）才填，例如
#       FB_SIGN_ENTITLEMENTS="$EXPANDED_CODE_SIGN_ENTITLEMENTS"。
SIGN_ENTITLEMENTS_FILE="${FB_SIGN_ENTITLEMENTS:-}"

# 是否输出每一步细节（0=只输出摘要，构建日志更干净）。
VERBOSE="${FB_VERBOSE:-0}"

# codesign 的时间戳策略：本地上架 iOS 用 none 即可；macOS 公证改成 --timestamp。
CODESIGN_TIMESTAMP="${FB_CODESIGN_TIMESTAMP-}"
if [ -z "$CODESIGN_TIMESTAMP" ]; then
    CODESIGN_TIMESTAMP="--timestamp=none"
fi

# =============================== 日志函数 ===================================
log()  { printf '[%s] %s\n' "$SCRIPT_LABEL" "$*"; }
vlog() { if [ "$VERBOSE" = "1" ]; then printf '[%s]   %s\n' "$SCRIPT_LABEL" "$*"; fi; }
warn() { printf '[%s] 警告: %s\n' "$SCRIPT_LABEL" "$*" >&2; }
die()  { printf '[%s] 错误: %s\n' "$SCRIPT_LABEL" "$*" >&2; exit 1; }

# ======================= 一、读取并校验 Xcode 环境变量 =======================
# TARGET_BUILD_DIR 比 BUILT_PRODUCTS_DIR 更准确（会考虑 DSTROOT/配置差异），优先用它。
BUILD_DIR_IN="${TARGET_BUILD_DIR:-${BUILT_PRODUCTS_DIR:-}}"
if [ -z "$BUILD_DIR_IN" ]; then
    die "未检测到 TARGET_BUILD_DIR / BUILT_PRODUCTS_DIR。本脚本必须在 Xcode 的 Run Script 构建阶段执行，不能手动 ./ 运行。"
fi

WRAPPER_NAME="${WRAPPER_NAME:-}"
if [ -z "$WRAPPER_NAME" ]; then
    die "未检测到 WRAPPER_NAME（应为 Foo.app / Foo.framework / Foo.appex）。请确认 Run Script 挂在正确 target 上。"
fi

APP_DIR="$BUILD_DIR_IN/$WRAPPER_NAME"
FRAMEWORKS_DIR="$APP_DIR/$DEST_SUBDIR"

# EXECUTABLE_NAME 正常由 Xcode 提供；兜底：去掉产品扩展名当可执行文件名。
EXECUTABLE_NAME="${EXECUTABLE_NAME:-${PRODUCT_NAME:-}}"
if [ -z "$EXECUTABLE_NAME" ]; then
    EXECUTABLE_NAME="${WRAPPER_NAME%.*}"
fi
MAIN_BIN="$APP_DIR/$EXECUTABLE_NAME"

if [ ! -d "$APP_DIR" ]; then
    die "产物目录不存在: $APP_DIR（Run Script 是否被放到了编译/Copy Files 之前？）"
fi
if [ ! -f "$MAIN_BIN" ]; then
    die "主可执行文件不存在: $MAIN_BIN（EXECUTABLE_NAME=$EXECUTABLE_NAME 是否正确？）"
fi

# 命令行工具自检：缺失时给出可执行的处理建议，而不是让后面的命令报错。
for _tool in otool install_name_tool codesign lipo file; do
    if ! command -v "$_tool" >/dev/null 2>&1; then
        die "缺少命令行工具: $_tool。请执行 xcode-select --install 或在 Xcode 中安装 Command Line Tools。"
    fi
done
unset _tool

# ------------------------------------------------------------------ 平台信息
PLATFORM_NAME="${PLATFORM_NAME:-}"
SDK_NAME="${SDK_NAME:-}"
IS_SIMULATOR=0
case "$SDK_NAME" in
    *simulator*) IS_SIMULATOR=1 ;;
esac
if [ -z "$SDK_NAME" ]; then
    case "$PLATFORM_NAME" in
        *simulator*) IS_SIMULATOR=1 ;;
    esac
fi

# 目标架构：优先取 Xcode 的 ARCHS，取不到就从主二进制里读。
ARCHS_STR="${ARCHS:-}"
if [ -z "$ARCHS_STR" ]; then
    ARCHS_STR="$(lipo -archs "$MAIN_BIN" 2>/dev/null || true)"
fi
if [ -z "$ARCHS_STR" ]; then
    ARCHS_STR="unknown"
fi

# ------------------------------------------------------------------ 签名策略
# CODE_SIGNING_ALLOWED=NO（如某些 CI / 静态分析配置）时不要签名，否则会失败。
CODE_SIGNING_ALLOWED="${CODE_SIGNING_ALLOWED:-YES}"
DO_SIGN=1
if [ "$CODE_SIGNING_ALLOWED" = "NO" ]; then
    DO_SIGN=0
fi

# EXPANDED_CODE_SIGN_IDENTITY 由 Xcode 展开：真机是证书 hash，模拟器通常是 "-"。
SIGN_IDENTITY="${EXPANDED_CODE_SIGN_IDENTITY:-}"
if [ -z "$SIGN_IDENTITY" ]; then
    SIGN_IDENTITY="-"
    if [ "$DO_SIGN" = "1" ]; then
        warn "EXPANDED_CODE_SIGN_IDENTITY 为空，退化为 ad-hoc 签名（-）。若真机安装报签名错误，请检查 Code Signing 设置。"
    fi
fi

# macOS 目标且开了 Hardened Runtime 时，被重签的库也要带上 runtime 标记。
ADD_RUNTIME=0
case "$PLATFORM_NAME" in
    macosx*)
        if [ "${ENABLE_HARDENED_RUNTIME:-NO}" = "YES" ]; then
            ADD_RUNTIME=1
        fi
        ;;
esac

# ------------------------------------------------------- 沙箱相关配置提示
if [ "${ENABLE_USER_SCRIPT_SANDBOXING:-NO}" = "YES" ]; then
    warn "ENABLE_USER_SCRIPT_SANDBOXING=YES：本脚本要读取工程目录之外的 dylib 并写回 bundle。"
    warn "  若下面出现 Operation not permitted，请把该 target 的 ENABLE_USER_SCRIPT_SANDBOXING 改为 NO，"
    warn "  或把源 dylib 全部加入 Run Script 的 Input Files、把 Frameworks 目录加入 Output Files。"
fi

# =============================== 工具函数 ===================================
is_macho() {
    [ -f "$1" ] || return 1
    case "$(file -b "$1" 2>/dev/null)" in
        *Mach-O*) return 0 ;;
    esac
    return 1
}

# 从 otool -L 输出中提取依赖列表：
#   * tail -n +2 丢掉首行 “<binary>:” 头（它以 / 开头，会被误当成依赖）；
#   * 剔除缩进与 "(compatibility ...)" 尾巴，install name 含空格也不会被截断；
#   * 只保留以 / 或 @ 开头的行，并排除以 ":" 结尾的 section 头，
#     顺带过滤 fat 文件的 "Fat headers"、"(architecture arm64):" 等非依赖行。
dep_list() {
    otool -L "$1" 2>/dev/null \
        | tail -n +2 \
        | sed -e 's/^[[:space:]]*//' -e 's/[[:space:]]*(compatibility.*$//' \
        | awk '/^[\/@]/ && $0 !~ /:[[:space:]]*$/ {print}'
}

# 当前二进制的 LC_RPATH 列表
rpaths_of() {
    otool -l "$1" 2>/dev/null | awk '
        $1=="cmd" && $2=="LC_RPATH" { want=1; next }
        want==1 && $1=="path"       { print $2; want=0; next }
        want==1 && $1=="cmd"        { want=0 }
    '
}

# 读取 dylib 当前的 install name（-id）
current_id() {
    otool -D "$1" 2>/dev/null | tail -n +2 | head -n 1
}

# 额外搜索目录兜底（冒号分隔的列表）
search_extra_dirs() {
    local rel="$1" dir
    local IFS=':'
    for dir in $EXTRA_SEARCH_DIRS; do
        if [ -n "$dir" ] && [ -f "$dir/$rel" ]; then
            printf '%s\n' "$dir/$rel"
            return 0
        fi
    done
    return 1
}

# 把一条 install name 解析成真实文件路径。
# "$2" 是“发起引用的二进制”，@loader_path / @rpath 都以它为基准。
resolve_dep() {
    local dep="$1" ref="$2" rel p cand
    case "$dep" in
        /*)
            printf '%s\n' "$dep"
            return 0
            ;;
        @loader_path/*)
            printf '%s\n' "$(dirname "$ref")/${dep#@loader_path/}"
            return 0
            ;;
        @executable_path/*)
            printf '%s\n' "$(dirname "$MAIN_BIN")/${dep#@executable_path/}"
            return 0
            ;;
        @rpath/*)
            rel="${dep#@rpath/}"
            while IFS= read -r p; do
                [ -n "$p" ] || continue
                case "$p" in
                    @loader_path*)     cand="$(dirname "$ref")/${p#@loader_path/}" ;;
                    @executable_path*) cand="$(dirname "$MAIN_BIN")/${p#@executable_path/}" ;;
                    *)                 cand="$p" ;;
                esac
                if [ -f "$cand/$rel" ]; then
                    printf '%s\n' "$cand/$rel"
                    return 0
                fi
            done <<< "$(rpaths_of "$ref")"
            # 兜底 1：目标 Frameworks 目录（增量构建时库已就位）
            if [ -f "$FRAMEWORKS_DIR/$rel" ]; then
                printf '%s\n' "$FRAMEWORKS_DIR/$rel"
                return 0
            fi
            # 兜底 2：用户配置的额外搜索目录
            if search_extra_dirs "$rel"; then
                return 0
            fi
            return 1
            ;;
        *)
            return 1
            ;;
    esac
}

# 路径是否已经在 bundle 内部（已嵌入过的产物不再重复处理）
is_inside_bundle() {
    case "$1" in
        "$APP_DIR"/*) return 0 ;;
    esac
    return 1
}

# 若路径位于某个 xxx.framework 内部，输出该 framework 目录
framework_parent() {
    case "$1" in
        *.framework/*) printf '%s\n' "${1%%.framework/*}.framework" ;;
    esac
}

# 依赖的架构是否与本次构建的 ARCHS 有交集（读不到架构信息时按兼容处理）
arch_compatible() {
    local lib="$1" lib_archs a
    lib_archs="$(lipo -archs "$lib" 2>/dev/null || true)"
    if [ -z "$lib_archs" ]; then
        return 0
    fi
    for a in $lib_archs; do
        case " $ARCHS_STR " in
            *" $a "*) return 0 ;;
        esac
    done
    return 1
}

# 在临时目录里的工作文件（bash 3.2 没有关联数组，用文件当表更稳）
TMP_DIR="$(mktemp -d "${TMPDIR:-/tmp}/frameworkbuilder.XXXXXX")" || die "无法创建临时目录"
cleanup() { rm -rf "$TMP_DIR"; }
trap cleanup EXIT

DEPS_FILE="$TMP_DIR/deps.tsv"        # key \t src \t kind(file|bundle) \t install_name
TARGETS_FILE="$TMP_DIR/targets"      # 需要修正引用的“引用方”二进制
COPIED_FILE="$TMP_DIR/copied"        # 本次新拷贝/更新的二进制
MODIFIED_FILE="$TMP_DIR/modified"    # 被 install_name_tool 改动过的二进制
SIGNED_FILE="$TMP_DIR/signed"        # 本次已签名的对象（去重）
: > "$DEPS_FILE"
: > "$TARGETS_FILE"
: > "$COPIED_FILE"
: > "$MODIFIED_FILE"
: > "$SIGNED_FILE"

dep_recorded() {
    awk -F'\t' -v k="$1" '$1==k{found=1} END{exit (found?0:1)}' "$DEPS_FILE"
}

dep_src() {
    awk -F'\t' -v k="$1" '$1==k{print $2; exit}' "$DEPS_FILE"
}

dep_install_name() {
    awk -F'\t' -v k="$1" '$1==k{print $4; exit}' "$DEPS_FILE"
}

record_modified() {
    if ! grep -Fqx "$1" "$MODIFIED_FILE" 2>/dev/null; then
        printf '%s\n' "$1" >> "$MODIFIED_FILE"
    fi
}

# ===================== 二、递归收集依赖（含依赖的依赖） =====================
# 参数：一个 Mach-O 二进制路径。收集到的库写进 DEPS_FILE，并按需递归。
scan_binary() {
    local bin="$1"
    local dep resolved src_path bin_path key kind install_name fw_parent prev lib_archs

    while IFS= read -r dep; do
        [ -n "$dep" ] || continue

        # 系统库 / Swift 运行时（iOS 12.2+ 已在系统内）不搬
        case "$dep" in
            /usr/lib/*|/System/*|/Library/Apple/*)
                vlog "跳过系统库: $dep"
                continue
                ;;
        esac

        if ! resolved="$(resolve_dep "$dep" "$bin")"; then
            # 解析不到的依赖不阻断（可能是由其它 job 提供的），但必须显式提示
            warn "依赖无法解析，已跳过: $dep（引用者: ${bin#$APP_DIR/}）"
            continue
        fi

        if is_inside_bundle "$resolved"; then
            vlog "已在 bundle 内，跳过: ${resolved#$APP_DIR/}"
            continue
        fi

        if [ ! -e "$resolved" ]; then
            warn "依赖文件不存在，已跳过: $resolved"
            continue
        fi
        if ! is_macho "$resolved"; then
            warn "依赖不是 Mach-O 文件，已跳过: $resolved"
            continue
        fi
        if ! arch_compatible "$resolved"; then
            lib_archs="$(lipo -archs "$resolved" 2>/dev/null || echo unknown)"
            if [ "$STRICT_ARCH_CHECK" = "1" ]; then
                die "架构不兼容: $resolved 只包含 [$lib_archs]，本次构建目标为 [$ARCHS_STR]。请换成同时包含 $ARCHS_STR 的库，或设置 FB_STRICT_ARCH_CHECK=0 降级为警告。"
            fi
            warn "架构不兼容，已跳过: $resolved [$lib_archs] vs [$ARCHS_STR]（该库的引用会保持绝对路径，运行时可能加载失败）"
            continue
        fi

        bin_path="$resolved"
        fw_parent="$(framework_parent "$resolved")"
        if [ -n "$fw_parent" ]; then
            # 依赖是某个 framework 的内部二进制：整包拷贝，install name 指向包内二进制
            key="$(basename "$fw_parent")"
            install_name="@rpath/$key/$(basename "$resolved")"
            kind="bundle"
            src_path="$fw_parent"
        else
            key="$(basename "$resolved")"
            install_name="@rpath/$key"
            kind="file"
            src_path="$resolved"
        fi

        if dep_recorded "$key"; then
            prev="$(dep_src "$key")"
            if [ "$prev" != "$src_path" ]; then
                warn "同名依赖重复，保留先出现的那个: $key（已记录 $prev，忽略 $src_path）"
            fi
            continue
        fi

        printf '%s\t%s\t%s\t%s\n' "$key" "$src_path" "$kind" "$install_name" >> "$DEPS_FILE"
        log "  收集 $install_name  <-  $src_path"
        scan_binary "$bin_path"
    done <<< "$(dep_list "$bin")"
}

log "开始处理 $WRAPPER_NAME（platform=${PLATFORM_NAME:-unknown}, sdk=${SDK_NAME:-unknown}, archs=$ARCHS_STR, simulator=$IS_SIMULATOR, 签名=$([ "$DO_SIGN" = "1" ] && echo "$SIGN_IDENTITY" || echo "跳过"))"

# 主二进制永远要处理
printf '%s\n' "$MAIN_BIN" >> "$TARGETS_FILE"

# 已嵌入的 framework / dylib 作为额外的“引用方”：它们自己也可能依赖绝对路径库
if [ "$PROCESS_EMBEDDED" = "1" ] && [ -d "$FRAMEWORKS_DIR" ]; then
    while IFS= read -r f; do
        [ -n "$f" ] || continue
        if is_macho "$f"; then
            printf '%s\n' "$f" >> "$TARGETS_FILE"
            vlog "已嵌入产物参与处理: ${f#$APP_DIR/}"
        fi
    done <<< "$(find "$FRAMEWORKS_DIR" -type f \( -name '*.dylib' -o -name '*.so' -o -path '*.framework/*' \) -print 2>/dev/null || true)"
fi

while IFS= read -r bin; do
    [ -n "$bin" ] || continue
    [ -f "$bin" ] || continue
    scan_binary "$bin"
done < "$TARGETS_FILE"

DEP_COUNT="$(awk 'END{print NR}' "$DEPS_FILE")"
if [ "$DEP_COUNT" -eq 0 ]; then
    log "未发现需要搬进 bundle 的绝对路径依赖，跳过后续步骤。"
    exit 0
fi

# ================= 三、拷贝依赖并改写 install name（先不签名） ===============
mkdir -p "$FRAMEWORKS_DIR"

while IFS=$'\t' read -r key src_path kind install_name; do
    [ -n "${key:-}" ] || continue
    dest="$FRAMEWORKS_DIR/$key"
    dest_bin="$dest"
    src_bin="$src_path"
    if [ "$kind" = "bundle" ]; then
        dest_bin="$dest/${install_name##*/}"
        src_bin="$src_path/${install_name##*/}"
    fi

    # 增量构建：目标已存在、比源新、且 install name 已正确 => 无需重复拷贝
    needs_copy=1
    if [ -e "$dest" ] && [ -f "$dest_bin" ]; then
        if [ "$dest_bin" -nt "$src_bin" ] && [ "$(current_id "$dest_bin")" = "$install_name" ]; then
            needs_copy=0
        fi
    fi

    if [ "$needs_copy" = "1" ]; then
        if [ "$kind" = "bundle" ]; then
            rm -rf "$dest"
            cp -R "$src_path" "$dest" || die "拷贝 framework 失败: $src_path -> $dest"
            chmod -R u+w "$dest" 2>/dev/null || true
        else
            cp -f "$src_path" "$dest" || die "拷贝动态库失败: $src_path -> $dest"
            chmod u+w "$dest" 2>/dev/null || true
        fi
        # 自身 id 改成 @rpath/...，让它能被 Frameworks 目录里的引用方找到
        install_name_tool -id "$install_name" "$dest_bin" \
            || die "修改 install name 失败（$dest_bin）。若提示 load command 空间不足，请给该库/链接参数加 -headerpad_max_install_names。"
        log "  拷贝 $install_name  <-  $src_path"
        printf '%s\n' "$dest_bin" >> "$COPIED_FILE"
    else
        vlog "已是最新，跳过拷贝: ${dest#$APP_DIR/}"
    fi
done < "$DEPS_FILE"

# ===================== 四、改写所有引用方对依赖的引用 =======================
# 两类需要修正的引用：
#   A) 绝对路径指向 Frameworks 下已有的产物（真机必然加载失败）；
#   B) 绝对路径指向本次刚拷进 Frameworks 的库。
# 已经是 @rpath/@loader_path 且能正确解析的引用不动，避免无谓地破坏签名。
rewrite_refs() {
    local bin="$1" dep resolved fw_parent key want rel changed=0

    while IFS= read -r dep; do
        [ -n "$dep" ] || continue
        if ! resolved="$(resolve_dep "$dep" "$bin")"; then
            continue
        fi

        # 情况 A：绝对路径引用的是“已经在 Frameworks 里”的产物
        # （例如 Copy Files 已经拷过，或上一次构建留下）。真机运行时绝对路径
        # 一定失效，这里改写成 @rpath 相对引用。
        case "$dep" in
            /*)
                case "$resolved" in
                    "$FRAMEWORKS_DIR"/*)
                        rel="${resolved#$FRAMEWORKS_DIR/}"
                        # 只接受直接子项：name 或 X.framework/bin（更深层的不动）
                        case "$rel" in
                            */*/*) : ;;
                            *)
                                want="@rpath/$rel"
                                if [ "$dep" != "$want" ]; then
                                    install_name_tool -change "$dep" "$want" "$bin" \
                                        || die "改写引用失败: ${bin#$APP_DIR/} 中的 $dep -> $want（load command 空间不足时请加 -headerpad_max_install_names）"
                                    vlog "  ${bin#$APP_DIR/}: $dep -> $want"
                                    changed=1
                                fi
                                continue
                                ;;
                        esac
                        ;;
                esac
                ;;
        esac

        # 情况 B：引用的是本次刚拷进 Frameworks 的库
        # 用与收集阶段完全相同的规则算出 key，保证改写的目标就是刚拷进来的那个
        fw_parent="$(framework_parent "$resolved")"
        if [ -n "$fw_parent" ]; then
            key="$(basename "$fw_parent")"
        else
            key="$(basename "$resolved")"
        fi
        if ! dep_recorded "$key"; then
            continue
        fi
        want="$(dep_install_name "$key")"
        if [ -n "$want" ] && [ "$dep" != "$want" ]; then
            install_name_tool -change "$dep" "$want" "$bin" \
                || die "改写引用失败: ${bin#$APP_DIR/} 中的 $dep -> $want（load command 空间不足时请加 -headerpad_max_install_names）"
            vlog "  ${bin#$APP_DIR/}: $dep -> $want"
            changed=1
        fi
    done <<< "$(dep_list "$bin")"

    if [ "$changed" = "1" ]; then
        record_modified "$bin"
        ensure_rpath "$bin"
    fi
}

# 按二进制所在位置推导它需要的 LC_RPATH：
#   * App/Appex 主二进制：@executable_path/<Frameworks>
#   * Frameworks 下的产物：@loader_path(+/..) 回溯到 Frameworks 目录，
#     扁平 dylib 是 @loader_path，X.framework/X 是 @loader_path/..，
#     macOS 的 X.framework/Versions/A/X 会自动多回退几层。
ensure_rpath() {
    local bin="$1" want cur d up
    case "$bin" in
        "$MAIN_BIN")
            case "$WRAPPER_NAME" in
                *.framework) want="@loader_path/$DEST_SUBDIR" ;;
                *)           want="@executable_path/$DEST_SUBDIR" ;;
            esac
            ;;
        "$FRAMEWORKS_DIR"/*)
            d="$(dirname "$bin")"
            up=""
            while [ "$d" != "$FRAMEWORKS_DIR" ] && [ "$d" != "/" ] && [ "$d" != "." ]; do
                if [ -z "$up" ]; then
                    up=".."
                else
                    up="$up/.."
                fi
                d="$(dirname "$d")"
            done
            if [ -z "$up" ]; then
                want="@loader_path"
            else
                want="@loader_path/$up"
            fi
            ;;
        *)
            want="@loader_path"
            ;;
    esac

    while IFS= read -r cur; do
        if [ "$cur" = "$want" ]; then
            vlog "rpath 已存在: ${bin#$APP_DIR/} -> $want"
            return 0
        fi
    done <<< "$(rpaths_of "$bin")"

    if ! install_name_tool -add_rpath "$want" "$bin" 2>"$TMP_DIR/rpath.err"; then
        cat "$TMP_DIR/rpath.err" >&2
        die "为 ${bin#$APP_DIR/} 添加 rpath $want 失败。通常是二进制 load command 空间不足：请在 Build Settings -> Other Linker Flags 增加 -headerpad_max_install_names 后 Clean Build。"
    fi
    record_modified "$bin"
    log "  添加 rpath $want -> ${bin#$APP_DIR/}"
}

# 先修主二进制与已嵌入产物，再修本次拷贝进来的库（库自身也可能依赖别的库）
{
    cat "$TARGETS_FILE"
    cat "$COPIED_FILE"
} > "$TMP_DIR/all_bins"

while IFS= read -r bin; do
    [ -n "$bin" ] || continue
    [ -f "$bin" ] || continue
    rewrite_refs "$bin"
done < "$TMP_DIR/all_bins"

# =========================== 五、按需重新签名 ===============================
# 只签“被改动 / 新拷贝”的产物：
#   * 未改动的二进制保持原签名，避免重复签名把上游签名覆盖坏；
#   * App 主二进制交给 Xcode 的 Code Sign 阶段（它还要合并 entitlements）。
#
# 签名对象：framework 的内部二进制签整个 .framework 包（这样 _CodeSignature
# 与 Info.plist 一起被重新封签）；普通 dylib 直接签文件。
sign_target_for() {
    local bin="$1" fw
    fw="$(framework_parent "$bin")"
    if [ -n "$fw" ] && [ "$(dirname "$bin")" = "$fw" ]; then
        printf '%s\n' "$fw"
    else
        printf '%s\n' "$bin"
    fi
}

sign_item() {
    local target
    target="$(sign_target_for "$1")"

    if [ "$DO_SIGN" != "1" ]; then
        vlog "CODE_SIGNING_ALLOWED=NO，跳过签名: ${target#$APP_DIR/}"
        return 0
    fi

    # 同一次构建里同一个对象只签一次，避免重复签名
    if grep -Fqx "$target" "$SIGNED_FILE" 2>/dev/null; then
        return 0
    fi

    set -- --force --sign "$SIGN_IDENTITY" --generate-entitlement-der
    set -- "$@" "$CODESIGN_TIMESTAMP"
    if [ -n "$SIGN_ENTITLEMENTS_FILE" ]; then
        set -- "$@" --entitlements "$SIGN_ENTITLEMENTS_FILE"
    fi
    if [ "$ADD_RUNTIME" = "1" ]; then
        set -- "$@" --options runtime
    fi

    if ! codesign "$@" "$target"; then
        die "codesign 失败: ${target#$APP_DIR/}（identity=$SIGN_IDENTITY）。请确认该 identity 在本机钥匙串中存在、且未被 Xcode 覆盖为其他证书。"
    fi
    printf '%s\n' "$target" >> "$SIGNED_FILE"

    if ! codesign --verify "$target" >/dev/null 2>&1; then
        warn "签名校验未通过: ${target#$APP_DIR/}（真机安装时可能被拒）"
    fi
    vlog "签名完成: ${target#$APP_DIR/}"
}

SIGN_COUNT=0
if [ "$DO_SIGN" = "1" ]; then
    while IFS= read -r bin; do
        [ -n "$bin" ] || continue
        [ -f "$bin" ] || continue
        sign_item "$bin"
    done < "$COPIED_FILE"

    while IFS= read -r bin; do
        [ -n "$bin" ] || continue
        [ -f "$bin" ] || continue
        # 主二进制不签（Xcode 会签整个 bundle）
        if [ "$bin" = "$MAIN_BIN" ]; then
            vlog "主二进制由 Xcode Code Sign 阶段签名: ${bin#$APP_DIR/}"
            continue
        fi
        # 已在新拷贝列表里签过的不重复签
        if grep -Fqx "$bin" "$COPIED_FILE" 2>/dev/null; then
            continue
        fi
        sign_item "$bin"
    done < "$MODIFIED_FILE"

    SIGN_COUNT="$(awk 'END{print NR}' "$SIGNED_FILE")"
fi

log "完成：处理依赖 $DEP_COUNT 个，签名产物 $SIGN_COUNT 个（platform=${PLATFORM_NAME:-unknown}, archs=$ARCHS_STR）"
