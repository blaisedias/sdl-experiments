#include "json.h"

#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <SDL2/SDL.h>
#include "application.h"
#include "widgets_internal.h"
#include "widgets_json.h"
#include "actions.h"
#include "logging.h"
#include "util.h"
#include "conversion.h"

#define bool  SDL_bool
float scalef = 1.0;

static const char* widget_type_strings[] = {
    "",
    "image",
    "button",
    "multistate_button",
    "vumeter",
    "slider",
    "text",
    "vslider",
    ""
};

static inline size_t size_t_from_off_t(off_t v) {
    assert(v >= 0);
    return (size_t)v;
}

static widget_type_t tokenise_widget(const char* str) {
    if (str == NULL) {
        return WIDGET_NONE;
    }
    for(int x=0; x < ARRAYLEN(widget_type_strings); ++x) {
        if (0 == strcmp(widget_type_strings[x], str)) {
            return x;
        }
    }
    return WIDGET_END;
}

typedef enum {
    JT_NONE,
    JT_SCREEN,
    JT_WIDGETS,

    JT_X,
    JT_Y,
    JT_W,
    JT_H,
    JT_LOCATION,
    JT_POSITION,
    JT_CONTAINER,

    JT_IMAGE,
    JT_IMAGE_SCALING,

    JT_BUTTON,
    JT_MULTISTATE_BUTTON,

    JT_ACTION,
    JT_STATE,
    JT_STATES,
    JT_HOTSPOT,
    JT_HOTSPOT_EDGE,
    JT_FOCUS_ENABLE,
    JT_HIDDEN,

    JT_SELECT,

    JT_RANGE,
    JT_RANGE_START,
    JT_RANGE_END,
    JT_INTERACTIVE,
    JT_SLIDER_VALUE,

// order of bar, pick, bar-start, bar-end should match slider_reosurce_ID_t enum
    JT_BAR,
    JT_PICK,
    JT_BAR_END,
    JT_WIDTH,
    JT_HEIGHT,

    JT_TEXT_FORMAT,
    JT_TEXT_TIMEDATE_FORMAT,
    JT_TEXT_CONTENT,
    JT_TEXT_FONT,
    JT_TEXT_FONT_SIZE,
    JT_TEXT_COLOUR,
    JT_TEXT_JUSTIFICATION,
    JT_TEXT_Y_SCALING_THRESHOLD,

    JT_RED,
    JT_GREEN,
    JT_BLUE,
    JT_ALPHA,

    JT_PLAYER_VALUE,
    JT_PLAYER_RANGE_VALUE,
    JT_RUNTIME_VALUE,

    JT_EQUAL_HORIZONTAL_SPACING,
    JT_SYNC_ON_ACTION,

    JT_STATIC,

    JT_NAME,
    JT_ORDER,
    JT_END,

} json_token;

static const char* json_token_strings[]= {
    "",
    "screen",
    "widgets",

    "x",
    "y",
    "w",
    "h",
    "location",
    "position",
    "container",

    "image",
    "image_scaling",

    "button",
    "multistate_button",

    "action",
    "state",
    "states",
    "hotspot",
    "hotspot_edge",
    "focus_enable",
    "hidden",

    "select",

    "range",
    "start",
    "end",
    "interactive",
    "value",

    "bar",
    "pick",
    "bar_end",
    "width",
    "height",

    "format",
    "timedate-format",
    "content",
    "font",
    "font_size",
    "colour",
    "justification",
    "y_scaling_threshold",

    "red",
    "green",
    "blue",
    "alpha",

    "player_value",
    "player_range_value",
    "runtime_value",

    "equal_horizontal_spacing",

    "sync_on_action",

    "static",

    "name",
    "order",

    "",
};

static json_token tokenise(json_object_entry* joe) {
    for(int x=0; x < ARRAYLEN(json_token_strings); ++x) {
        if ( 0 == strcmp(json_token_strings[x], joe->name)) {
            return x;
        }
    }
    return JT_END;
}

static const char* edge_strings[] = {
    "",
    "left",
    "top",
    "right",
    "bottom"
};

static hotspot_edge_t tokenise_hotspot_edge(const char* str) {
    if (str == NULL) {
        return EDGE_NONE;
    }
    for(int x=0; x < ARRAYLEN(edge_strings); ++x) {
        if (0 == strcmp(edge_strings[x], str)) {
            return x;
        }
    }
    return EDGE_NONE;
}


static const char* image_scaling_strings[] = {
    "fit",
    "center",
    "stretch",
};

static image_scaling_t tokenise_image_scaling(const char* str) {
    if (str == NULL) {
        return IMAGE_FIT;
    }
    for(int x=0; x < ARRAYLEN(image_scaling_strings); ++x) {
        if (0 == strcmp(image_scaling_strings[x], str)) {
            return x;
        }
    }
    return IMAGE_FIT;
}


static json_value* get_object_value(json_value* value, json_token jt) {
    if (value == NULL) {
        error_printf("get_object_value: value==NULL\n");
        return NULL;
    }
    if (value->type != json_object) {
        error_printf("get_object_value: != object\n");
        return NULL;
    }
    for (unsigned x=0; x < value->u.object.length; x++) {
        if (jt == tokenise(value->u.object.values + x) ) {
            return value->u.object.values[x].value;
        }
    }
    return NULL;
}

static json_value* get_object_object_value(json_value* value, json_token jt) {
    value = get_object_value(value, jt);
    if (value && value->type == json_object) {
        return value;
    }
    return NULL;
}

static int get_object_int_value(json_value* value, json_token jt, int default_value) {
    value = get_object_value(value, jt);
    if (value && value->type == json_integer) {
        return int_from_int64_t(value->u.integer);
    }
    return default_value;
}

static uint8_t get_object_uint8_value(json_value* value, json_token jt, uint8_t default_value) {
    value = get_object_value(value, jt);
    if (value && value->type == json_integer) {
        if (value->u.integer >= 0 && value->u.integer <= 256) {
            return (uint8_t)value->u.integer;
        } else {
            error_printf("get_object_uint8_value: got value %d\n", value->u.integer);
        }
    }
    return default_value;
}

static int get_scaled_object_int_value(json_value* value, json_token jt, int default_value) {
    value = get_object_value(value, jt);
    if (value && value->type == json_integer) {
        return (int)((float)value->u.integer*scalef);
    }
    return default_value;
}


static const char* get_object_string_value(json_value* value, json_token jt, const char* default_value) {
    value = get_object_value(value, jt);
    if (value && value->type == json_string) {
            return value->u.string.ptr;
    }
    return default_value;
}

static const char* get_object_string_value_dup(json_value* value, json_token jt, const char* default_value) {
    value = get_object_value(value, jt);
    if (value && value->type == json_string) {
            return strdup(value->u.string.ptr);
    }
    if (default_value) {
        return strdup(default_value);
    }
    return default_value;
}

static bool get_object_boolean_value(json_value* value, json_token jt, bool default_value) {
    value = get_object_value(value, jt);
    if (value && value->type == json_boolean) {
            return (bool)value->u.boolean;
    }
    return default_value;
}

static double get_object_double_value(json_value* value, json_token jt, double default_value) {
    value = get_object_value(value, jt);
    if (value && value->type == json_double) {
            return value->u.dbl;
    }
    return default_value;
}

static float get_object_float_value(json_value* value, json_token jt, float default_value) {
    return (float) get_object_double_value(value, jt, (double) default_value);
}


static void deserialise_container(json_value* value, SDL_Rect* container, view_context_t* ctx) {
    if (value == NULL) {
//        error_printf("deserialise_container value==NULL\n");
        return;
    }
    if (value->type != json_object) {
        error_printf("deserialise_container: value != object\n");
        return;
    }
    container->x = get_scaled_object_int_value(value, JT_X, container->x);
    container->y = get_scaled_object_int_value(value, JT_Y, container->y);
    container->w = get_scaled_object_int_value(value, JT_W, container->w);
    if (container->w <= 0) {
        container->w = ctx->app->window_rect.w + container->w - container->x;
    }
    container->h = get_scaled_object_int_value(value, JT_H, container->h);
    if (container->h <= 0) {
        container->h = ctx->app->window_rect.h + container->h - container->y;
    }
}


typedef enum {
    P_NONE,
    P_TOP,
    P_BOTTOM,
    P_LEFT,
    P_RIGHT,
    P_CENTER,
    P_END
} position;

const char* position_strings[] = {
    "",
    "top",
    "bottom",
    "left",
    "right",
    "center",
    ""
};

static position tokenise_position(const char* str) {
    if (str) {
        for(int x=0; x < ARRAYLEN(position_strings); ++x) {
            if (0 == strcmp(str, position_strings[x])) {
                return x;
            }
        }
        return P_END;
    }
    return P_NONE;
}

static void deserialise_position(json_value* value, SDL_Rect* container, SDL_Rect* rect, view_context_t* ctx) {
    UNUSED(ctx);
    if (value == NULL) {
        error_printf("deserialise_position: value==NULL\n");
        return;
    }
    if (value->type != json_object) {
        error_printf("deserialise_position: value != object\n");
        return;
    }

    {
        const char* strX = get_object_string_value(value, JT_X, NULL);
        if (strX != NULL ) {
            if (get_object_string_value(value, JT_W, NULL) != NULL) {
                error_printf("deserialise_position: one of x or w must be an absolute value");
                rect->x = container->x;
                rect->w = container->w;
            } else {
                rect->w = get_scaled_object_int_value(value, JT_W, container->w);
                if (rect->w <= 0) {
                    //  zero or negative values for width => value is a margin from right edge
                    //  however since x position may be derived from the width,
                    //  it is not possible to set width correctly
                    //  so set width to container width - margin value 
                    rect->w += container->w;
                }
                switch(tokenise_position(strX)) {
                    case P_LEFT:
                        rect->x = container->x;
                        break;
                    case P_CENTER:
                        rect->x = container->x + (container->w - rect->w)/2;
                        break;
                    case P_RIGHT:
                        rect->x = container->x + container->w - rect->w -1;
                        break;
                    case P_TOP:
                    case P_BOTTOM:
                    case P_END:
                    case P_NONE:
                    default:
                        error_printf("deserialise_position: invalid string value for x= %s\n", strX);
                        rect->x = container->x;
                        break;
                }
            }
        } else {
            rect->x = get_scaled_object_int_value(value, JT_X, 0);
            rect->w = get_scaled_object_int_value(value, JT_W, container->w);
            if (rect->x < 0) {
                //  negative values for x => value is a margin from container right edge
                rect->x += container->x + container->w - 1;
            } else {
                rect->x += container->x;
            }
            if (rect->w <= 0) {
                //  negative values for width => value is a margin from right edge
                rect->w += container->w - rect->x;
            }
        }
    }

    {
        const char* strY = get_object_string_value(value, JT_Y, NULL);
        if (strY != NULL) {
            if (get_object_string_value(value, JT_H, NULL) != NULL) {
                error_printf("deserialise_position: one of y or h must be an absolute value");
                rect->y = container->y;
                rect->h = container->h;
                return;
            } else {
                rect->h = get_scaled_object_int_value(value, JT_H, container->h);
                if (rect->h <= 0) {
                    //  zero or negative values for height => value is a margin from bottom edge
                    //  however since y position may be derived from the height,
                    //  it is not possible to set height correctly
                    //  so set height to container height - margin value 
                    rect->h += container->h;
                }
                switch(tokenise_position(strY)) {
                    case P_TOP:
                        rect->y = container->y;
                        break;
                    case P_CENTER:
                        rect->y = container->y + (container->h - rect->h)/2;
                        break;
                    case P_BOTTOM:
                        rect->y = container->y + container->h - rect->h -1;
                        break;
                    case P_LEFT:
                    case P_RIGHT:
                    case P_END:
                    case P_NONE:
                    default:
                        error_printf("deserialise_position invalid string value for y= %s\n",strY);
                        rect->y = container->y;
                        break;
                }
            }
        } else {
            rect->y = get_scaled_object_int_value(value, JT_Y, 0);
            rect->h = get_scaled_object_int_value(value, JT_H, container->h);
            if (rect->y < 0) {
                //  negative values for y => value is a margin from container bottom edge
                rect->y += container->y + container->h - 1;
            } else {
                rect->y += container->y;
            }
            if (rect->h <= 0) {
                //  negative values for height => value is a margin from bottom edge
                rect->h += container->h - rect->y;
            }
        }
    }
}

static void deserialise_location(json_value* value, view_context_t* ctx, SDL_Rect* container, widget_t* widget) {
    if (value == NULL) {
        error_printf("deserialise_location value==NULL\n");
        return;
    }
    if (value->type != json_object) {
        error_printf("deserialise_location != object\n");
        return;
    }

    // Default container is the full screen
    container->x = ctx->app->window_rect.x;
    container->y = ctx->app->window_rect.y;
    container->w = ctx->app->window_rect.w;
    container->h = ctx->app->window_rect.h;

    SDL_Rect rect = {container->x, container->y, container->w, container->h};

    deserialise_container(get_object_value(value, JT_CONTAINER), container, ctx);
    deserialise_position(get_object_value(value, JT_POSITION), container, &rect, ctx);
    json_printf("             : rect %d,%d,%d,%d \n", rect.x, rect.y, rect.w, rect.h );
    widget_rect(widget, &rect);
}

static void deserialise_one_widget_generic(widget_t* widget, json_value* value, view_context_t* ctx) {
    if (widget) {
        widget_set_static(widget, get_object_boolean_value(value, JT_STATIC, false));
        widget_set_player_value_key(widget, get_object_string_value(value, JT_PLAYER_VALUE, NULL));
        if (get_object_string_value(value, JT_PLAYER_RANGE_VALUE, NULL)) {
            widget_set_player_range_value_key(widget, get_object_string_value(value, JT_PLAYER_RANGE_VALUE, NULL));
        }
        widget_set_runtime_value_key(widget, get_object_string_value(value, JT_RUNTIME_VALUE, NULL));
        json_printf("     location\n");
        SDL_Rect container = {  -1, -1, -10000, -10000 };
        deserialise_location(get_object_value(value, JT_LOCATION), ctx, &container, widget);

        widget_action(widget, action_from_string(get_object_string_value(value, JT_ACTION, NULL)));
        json_printf("     action: %d %s\n",
            action_from_string(get_object_string_value(value, JT_ACTION, NULL)),
            get_object_string_value(value, JT_ACTION, NULL));

        widget_hide(widget, get_object_boolean_value(value, JT_HIDDEN, false));
        json_printf("     hidden: %d\n", widget->hidden);
        widget_hotspot(widget, get_object_boolean_value(value, JT_HOTSPOT, false));
        widget_hotspot_edge(widget, tokenise_hotspot_edge(get_object_string_value(value, JT_HOTSPOT_EDGE, NULL)), &container);
        json_printf("     hotspot: %d edge=%d, %s\n",
               widget->hotspot,
               tokenise_hotspot_edge(get_object_string_value(value, JT_HOTSPOT_EDGE, NULL)),
               get_object_string_value(value, JT_HOTSPOT_EDGE, NULL));
        widget_configure(widget);
    }
}

static void deserialise_one_widget(json_value* value, view_context_t* ctx) {
    if (value == NULL) {
        error_printf("deserialise_one_widget value==NULL\n");
        return;
    }
    if (value->type != json_object) {
        error_printf("deserialise_one_widget widget != object\n");
        return;
    }
    if (value->u.object.length != 1) {
        error_printf("deserialise_one_widget invalid object length\n");
        exit(EXIT_FAILURE);
    }
    const char* widget_typename = value->u.object.values[0].name;
    widget_type_t wdgt_type = tokenise_widget(value->u.object.values[0].name);
    switch(wdgt_type) {
        case WIDGET_NONE:
            error_printf("deserialise_one_widget: widget none\n");
            return;
        case WIDGET_END:
            error_printf("deserialise_one_widget: (END) unknown widget %s\n", widget_typename);
            return;
        case WIDGET_IMAGE:
        case WIDGET_BUTTON:
        case WIDGET_MULTISTATE_BUTTON:
        case WIDGET_VUMETER:
        case WIDGET_VSLIDER:
        case WIDGET_SLIDER:
        case WIDGET_TEXT:
            break;
        default:
            error_printf("deserialise_one_widget: (default) unknown widget %s\n", widget_typename);
            return;
    }
    json_printf("%s\n", widget_typename);
    value = value->u.object.values[0].value;
    if (value->type != json_object) {
        error_printf("deserialise_one_widget value != object\n");
        return;
    }
    widget_t* widget = NULL;
    switch(wdgt_type) {
        case WIDGET_NONE:
        case WIDGET_END:
            break;
        case WIDGET_IMAGE:
            {
                widget = widget_create_image(ctx);
                widget_image_path(widget, get_object_string_value(value, JT_IMAGE, NULL));
                json_printf("     image    %s\n", widget->image_path);
                widget_image_scaling(widget, tokenise_image_scaling(get_object_string_value(value, JT_IMAGE_SCALING, "fit")));
                deserialise_one_widget_generic(widget, value, ctx);
            }break;
        case WIDGET_BUTTON:
            {
                widget = widget_create_button(ctx);
                widget_image_path(widget, get_object_string_value(value, JT_IMAGE, NULL));
                json_printf("     image    %s\n", widget->image_path);
                deserialise_one_widget_generic(widget, value, ctx);
            }break;
        case WIDGET_TEXT:
            {
                widget = widget_create_text(ctx);
                widget_text_set_content(widget, get_object_string_value(value, JT_TEXT_CONTENT, NULL));
                json_printf("     content    %s\n", widget->sub.text.content);
                widget_text_set_format(widget, get_object_string_value(value, JT_TEXT_FORMAT, NULL));
                json_printf("     format     %s\n", widget->sub.text.format);
                widget_text_set_timedate_format(widget, get_object_string_value(value, JT_TEXT_TIMEDATE_FORMAT, NULL));
                json_printf("     tdformat   %s\n", widget->sub.text.timedate_format);
                int font_size = get_scaled_object_int_value(value, JT_TEXT_FONT_SIZE, 12);
                widget_text_set_font(widget, get_object_string_value(value, JT_TEXT_FONT, ctx->app->default_font_path), font_size);
                json_printf("     font       %p\n", widget->sub.text.font);
                json_printf("     fontsize   %p\n", font_size);
                widget_text_set_justification(widget, get_object_string_value(value, JT_TEXT_JUSTIFICATION, NULL));
                widget_text_set_y_scaling_threshold(widget, get_object_float_value(value, JT_TEXT_Y_SCALING_THRESHOLD, DEFAULT_WIDGET_TEXT_Y_SCALING_THRESHOLD));
                json_value* jcolour = get_object_object_value(value, JT_TEXT_COLOUR);
                if (jcolour) {
                    SDL_Color sdlcolour = { 0, 0, 0, 255};
                    sdlcolour.r =  get_object_uint8_value(jcolour, JT_RED, 0);
                    sdlcolour.g =  get_object_uint8_value(jcolour, JT_GREEN, 0);
                    sdlcolour.b =  get_object_uint8_value(jcolour, JT_BLUE, 0);
                    sdlcolour.a =  get_object_uint8_value(jcolour, JT_ALPHA, 255);
                    widget_text_set_colour(widget, sdlcolour);
                }
                deserialise_one_widget_generic(widget, value, ctx);
            }break;
        case WIDGET_MULTISTATE_BUTTON:
            {
                json_value* jstates = get_object_value(value, JT_STATES);
                if (jstates != NULL && jstates->type == json_array) {
                    json_printf("     states\n");
                    widget = widget_create_multistate_button(ctx, int_from_int64_t(jstates->u.array.length));
                    for(unsigned x=0; x < jstates->u.array.length; ++x) {
                        json_value* svalue = jstates->u.array.values[x];
                        widget_multistate_button_addstate(widget, x, 
                                get_object_string_value(svalue, JT_IMAGE, "__EMPTY__"),
                                action_from_string(get_object_string_value(svalue, JT_ACTION, NULL)),
                                action_from_string(get_object_string_value(svalue, JT_SYNC_ON_ACTION, NULL))
                                );
                        json_printf("              %d %s, %d %s, %s\n",
                                action_from_string(get_object_string_value(svalue, JT_ACTION, NULL)),
                                get_object_string_value(svalue, JT_ACTION, NULL),
                                action_from_string(get_object_string_value(svalue, JT_SYNC_ON_ACTION, NULL)),
                                get_object_string_value(svalue, JT_SYNC_ON_ACTION, NULL),
                                get_object_string_value(svalue, JT_IMAGE, "__EMPTY__"));
                    }
                } else {
                    error_printf("states is either missing or not an array %p", jstates);
                }
                deserialise_one_widget_generic(widget, value, ctx);
            }break;
        case WIDGET_VUMETER:
            {
                widget = widget_create_vumeter(ctx);
                // TODO remove this feature?
                widget_vumeter_select_by_name(widget, get_object_string_value(value, JT_SELECT, NULL));
                widget_vumeter_equal_horizontal_spacing(widget, get_object_boolean_value(value, JT_EQUAL_HORIZONTAL_SPACING, false));

                deserialise_one_widget_generic(widget, value, ctx);
            }break;
        case WIDGET_SLIDER:
        case WIDGET_VSLIDER:
            {
                widget = wdgt_type == WIDGET_SLIDER ? widget_create_slider(ctx) : widget_create_vslider(ctx);
                widget_slider_define_interactive(widget, get_object_boolean_value(value, JT_INTERACTIVE, true));
                deserialise_one_widget_generic(widget, value, ctx);
                {
                    json_value* jrange = get_object_object_value(value, JT_RANGE);
                    if (jrange) {
                        widget_slider_range(widget, 
                                get_object_int_value(jrange, JT_RANGE_START, 0),
                                get_object_int_value(jrange, JT_RANGE_END, 0)
                                );
                        json_printf("     range:%d %d\n",
                                get_object_int_value(jrange, JT_RANGE_START, 0),
                                get_object_int_value(jrange, JT_RANGE_END, 0)
                                );
                    }
                }
                json_printf("     resources:\n");
                for(slider_reosurce_ID_t resid = 0; resid < SLIDER_RESOURCE_COUNT; ++resid) {
                    json_value* jslider = get_object_object_value(value, JT_BAR+resid);
                    if (jslider) {
                        json_value* jimage = get_object_value(jslider, JT_IMAGE);
                        if (jimage && jimage->type == json_array) {
                            json_value* svalue = jimage->u.array.length >0? jimage->u.array.values[0]: NULL;
                            char* path1 = svalue? svalue->u.string.ptr: NULL;
                            svalue = jimage->u.array.length >1? jimage->u.array.values[1]: NULL;
                            char* path2 = svalue? svalue->u.string.ptr: NULL;
                            widget_slider_image_paths(widget, resid, path1, path2);
                            json_printf("              %d img=[%s,%s]\n", resid, path1, path2);
                        } else {
                            widget_slider_image_paths(widget, resid, 
                                    get_object_string_value(jslider, JT_IMAGE, NULL),
                                    get_object_string_value(jslider, JT_IMAGE, NULL)
                                    );
                            json_printf("              %d img=%s\n", resid, get_object_string_value(jslider, JT_IMAGE, NULL));
                        }

                        int def_w = 0;
                        int def_h = 0;
                        if (wdgt_type == WIDGET_SLIDER) {
                            if (JT_BAR+resid == JT_BAR_END) {
                                def_w = widget->rect.h / 9;
                            }
                            if (JT_BAR+resid == JT_PICK) {
                                def_w = widget->rect.h;
                                def_h = widget->rect.h;
                            }
                            widget_slider_image_width(widget, resid, 
                                    get_scaled_object_int_value(jslider, JT_WIDTH, def_w));
                            json_printf("              %d w=%d\n", resid, get_scaled_object_int_value(jslider, JT_WIDTH, def_w));
                            widget_slider_image_height(widget, resid, 
                                get_scaled_object_int_value(jslider, JT_HEIGHT, def_h));
                            json_printf("              %d h=%d\n", resid, get_scaled_object_int_value(jslider, JT_HEIGHT, def_h));
                        } else {
                            if (JT_BAR+resid == JT_BAR_END) {
                                def_h = widget->rect.w / 9;
                            }
                            if (JT_BAR+resid == JT_PICK) {
                                def_w = widget->rect.w;
                                def_h = widget->rect.w;
                            }
                            widget_slider_image_height(widget, resid, 
                                    get_scaled_object_int_value(jslider, JT_HEIGHT, def_h));
                            json_printf("              %d h=%d\n", resid, get_scaled_object_int_value(jslider, JT_HEIGHT, def_h));
                            widget_slider_image_width(widget, resid, 
                                get_scaled_object_int_value(jslider, JT_WIDTH, def_w));
                            json_printf("              %d w=%d\n", resid, get_scaled_object_int_value(jslider, JT_WIDTH, def_w));
                        }
                    }
                }
                deserialise_one_widget_generic(widget, value, ctx);
                {
                    json_value* slider_v =get_object_value(value, JT_SLIDER_VALUE);
                    if (slider_v && slider_v->type == json_integer) {
                        widget_slider_update_value(widget, int_from_int64_t(slider_v->u.integer), NULL);
                    }
                }
            }break;
        default:
            error_printf("deserialise_one_widget: unknown widget type %d\n", wdgt_type);
            break;
    }
    if (NULL == widget) {
        error_printf("deserialise_one_widget NULL widget for type %d\n", wdgt_type);
    }
}

static void deserialise_widgets(json_value* value, view_context_t* ctx) {
    if (value == NULL) {
        error_printf("deserialise_widgets value==NULL\n");
        return;
    }
    if (value->type != json_object) {
        error_printf("deserialise_widgets !object\n");
        return;
    }
    json_value* jwidgets = get_object_value(value, JT_WIDGETS);
    if (jwidgets && jwidgets->type == json_array) {
        for (unsigned x = 0; x < jwidgets->u.array.length; ++x) {
            deserialise_one_widget(jwidgets->u.array.values[x], ctx);
        }
    } else {
        error_printf("deserialise_widgets widgets object is missing or not an array %p\n", jwidgets);
    }
}

static bool deserialise_screen(json_value* value, view_context_t* ctx, SDL_Rect* rect) {
    UNUSED(ctx);
    if (value == NULL) {
        error_printf("deserialise_screen value==NULL\n");
        return false;
    }
    if (value->type != json_object) {
        error_printf("deserialise_screen !object\n");
        return false;
    }
    value = get_object_value(value, JT_SCREEN);
    if (value && value->type == json_object) {
        rect->x = get_object_int_value(value, JT_X, rect->x);
        rect->y = get_object_int_value(value, JT_Y, rect->x);
        rect->w = get_object_int_value(value, JT_W, rect->w);
        rect->h = get_object_int_value(value, JT_H, rect->h);
        return true;
    } else {
        error_printf("deserialise_value screen object is missing, defaulting to \n");
    }
    return false;
}

int deserialise_json(const char* json_str, const size_t len, view_context_t* ctx) {
    json_value* value = json_parse(json_str, (size_t)len);

    if (value == NULL) {
        error_printf("deserialise_json: failed to parse json string\n");
        return EXIT_FAILURE;
    }
    
    ctx->order = get_object_int_value(value, JT_ORDER, 0);
    ctx->name = get_object_string_value_dup(value, JT_NAME, "-");
    json_printf("view {%d,%d,%d,%d}\n",
            ctx->app->window_rect.x,
            ctx->app->window_rect.y,
            ctx->app->window_rect.w,
            ctx->app->window_rect.h);
    SDL_Rect spec_rect = {0, 0, 800, 480};
    if ( !deserialise_screen(value, ctx, &spec_rect) ) {
        error_printf("screen object is missing, defaulting to {%d,%d,%d,%d}\n",
                spec_rect.x, spec_rect.y, spec_rect.w, spec_rect.h);
    }

    scalef = MIN(
            (float)ctx->app->window_rect.w/(float)spec_rect.w,
            (float)ctx->app->window_rect.h/(float)spec_rect.h
            );
    debug_printf("scaling factor = %f\n", scalef);
    deserialise_widgets(value, ctx);
    json_value_free(value);
    return 0;
}

int deserialise_widgets_file(const char* filepath, view_context_t* ctx) {
    FILE *fp;
    struct stat filestatus;
    char* json_str;

    if ( stat(filepath, &filestatus) != 0) {
        error_printf("deserialise_widgets_file: file %s not found\n", filepath);
        return EXIT_FAILURE;
    }

    if( NULL ==  CALLOC(size_t_from_off_t(filestatus.st_size), json_str)) {
        error_printf("deserialise_widgets_file: OOM %d %s \n", filestatus.st_size, filepath);
        return EXIT_FAILURE;
    }

    fp = fopen(filepath, "rt");
    if (fp == NULL) {
        free(json_str);
        error_printf("deserialise_widgets_file: failed to open file %s \n", filepath);
        return EXIT_FAILURE;
    }

    if (1 != fread(json_str, size_t_from_off_t(filestatus.st_size), 1, fp)) {
        fclose(fp);
        free(json_str);
        error_printf("deserialise_widgets_file: failed to read file data %s \n", filepath);
        return EXIT_FAILURE;
    }

    fclose(fp);
    int rv = deserialise_json(json_str, size_t_from_off_t(filestatus.st_size), ctx);
    free(json_str);

    if (rv != 0) {
        error_printf("deserialise_widgets_file: failed to parse json file %s\n", filepath);
    }
    return rv;
}
