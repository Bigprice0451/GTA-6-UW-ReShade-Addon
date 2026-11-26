// English player-selection screen. Confirm the text and glyphs in a separate
// one-pixel pass before replacing the two icons. All other frames pass through.
texture GameFrame : COLOR;
sampler FrameSampler { Texture = GameFrame; MinFilter = POINT; MagFilter = POINT; };
texture MenuMatch { Width = 1; Height = 1; Format = R8; };
sampler MatchSampler { Texture = MenuMatch; MinFilter = POINT; MagFilter = POINT; };


void Fullscreen(uint id : SV_VertexID, out float4 pos : SV_Position, out float2 uv : TEXCOORD0)
{
    uv = float2((id << 1) & 2, id & 2);
    pos = float4(uv * float2(2,-2) + float2(-1,1), 0, 1);
}

// Both layouts present the 16:9 HUD centered at full output height.
float2 hud_uv(float2 hudPixel) {
    float2 p = hudPixel / float2(1920,1080);
    p.x = 0.5 + (p.x - 0.5) * ((16.0/9.0) * BUFFER_HEIGHT / BUFFER_WIDTH);
    return p;
}

float light(int x, int y)
{
    return dot(tex2Dlod(FrameSampler, float4(hud_uv(float2(x,y)+0.5),0,0)).rgb,
               float3(0.2126,0.7152,0.0722));
}

float match_offset(int dx)
{
    // Vertical strokes of ACCOUNT PICKER and PLAYER against gaps in the
    // same words. A one-pixel offset accommodates filtering on the capture.
        float stroke = min(min(light(1545+dx,1033), light(1569+dx,1033)),
                           min(light(1654+dx,1033), light(1830+dx,1033)));
        float gap = max(max(light(1552+dx,1033), light(1645+dx,1033)),
                        max(light(1765+dx,1033), light(1842+dx,1033)));
        float pad = min(light(1735,1028), light(1866,1028));
    return (stroke > gap + 0.31 && pad > gap + 0.31) ? 1 : 0;
}

float detect_menu() : SV_Target
{
    if (BUFFER_WIDTH == 3440 && BUFFER_HEIGHT == 1440) {
        float row = 1352.5 / BUFFER_HEIGHT;
        float stroke = min(tex2Dlod(FrameSampler,float4(2468.5/BUFFER_WIDTH,row,0,0)).r,
                           tex2Dlod(FrameSampler,float4(2441.5/BUFFER_WIDTH,row,0,0)).r);
        float gap = max(tex2Dlod(FrameSampler,float4(2475.5/BUFFER_WIDTH,row,0,0)).r,
                        tex2Dlod(FrameSampler,float4(2502.5/BUFFER_WIDTH,row,0,0)).r);
        float icons = min(tex2Dlod(FrameSampler,float4(2628.5/BUFFER_WIDTH,1338.5/BUFFER_HEIGHT,0,0)).r,
                          tex2Dlod(FrameSampler,float4(2889.5/BUFFER_WIDTH,1338.5/BUFFER_HEIGHT,0,0)).r);
        // Some forks expose screen narration between account picker and player.
        // Verify the extra circular glyph and the strokes and gaps in PLAYER.
        float thirdIcon = tex2Dlod(FrameSampler,float4(2008.5/BUFFER_WIDTH,1338.5/BUFFER_HEIGHT,0,0)).r;
        float playerInk = min(tex2Dlod(FrameSampler,float4(2704.5/BUFFER_WIDTH,row,0,0)).r,
                              tex2Dlod(FrameSampler,float4(2752.5/BUFFER_WIDTH,row,0,0)).r);
        float playerGap = max(tex2Dlod(FrameSampler,float4(2740.5/BUFFER_WIDTH,row,0,0)).r,
                              tex2Dlod(FrameSampler,float4(2767.5/BUFFER_WIDTH,row,0,0)).r);
        if (min(min(icons,thirdIcon),playerInk) > playerGap+0.5) return 0.5;
        return min(stroke,icons) > gap + 0.5 ? 1 : 0;
    }
    if (!((BUFFER_WIDTH == 1920 && BUFFER_HEIGHT == 1080) || (BUFFER_WIDTH == 3440 && BUFFER_HEIGHT == 1440))) return 0;
    return max(match_offset(0), max(match_offset(-1), match_offset(1)));
}

// Rasterize only the candidate key rectangles. The destination already contains
// the game frame. A nonmatching menu discards these fragments in place.
float4 PromptVertex(uint id : SV_VertexID) : SV_Position
{
    bool enter = id >= 6 && id < 12;
    bool extra = id >= 12;
    uint v = id % 6;
    float2 corner = float2(v == 1 || v == 4 || v == 5, v == 2 || v == 3 || v == 5);
    float2 center = float2(enter ? 1866 : 1735,1037);
    float scale = 1.0;
    if (BUFFER_WIDTH == 3440 && BUFFER_HEIGHT == 1440) {
        center = float2(extra ? 2012 : enter ? 2893 : 2630,1354);
        scale = 2.0;
    } else if (extra || BUFFER_WIDTH != 1920 || BUFFER_HEIGHT != 1080) return float4(0,0,0,1);
    float2 extent = float2(enter ? 19 : 16,16);
    float2 pixel = center + lerp(-extent,extent+1.0,corner)*scale;
    return float4(pixel/float2(BUFFER_WIDTH,BUFFER_HEIGHT)*float2(2,-2)+float2(-1,1),0,1);
}

float4 keycaps(float4 pos : SV_Position) : SV_Target
{
    float layout = tex2Dlod(MatchSampler,float4(0.5,0.5,0,0)).r;
    if (layout < 0.25) discard;
    float2 pixel = floor((pos.xy - float2((BUFFER_WIDTH - BUFFER_HEIGHT * (16.0/9.0)) * 0.5, 0)) * (1080.0 / BUFFER_HEIGHT));
    bool enter = pixel.x > 1800;
    float2 local = pixel - float2(enter ? 1866 : 1735, 1037);
    if (BUFFER_WIDTH == 3440) {
        if (pos.x < 2300 && layout > 0.75) discard;
        enter = pos.x > 2780;
        local = floor((pos.xy - float2(pos.x < 2300 ? 2012 : enter ? 2893 : 2630, 1354)) / 2.0);
    }
    float2 half_size = float2(enter ? 19 : 16, 16);
    float2 edge = abs(local) - half_size;
    float shade = max(edge.x, edge.y) > -2 ? 0.10 : 0.93;
    bool mark;
    if (enter) {
        // Return arrow, with its arrowhead facing left.
        mark = (local.x >= 6 && local.x <= 8 && local.y >= -7 && local.y <= 3)
            || (local.y >= 1 && local.y <= 3 && local.x >= -7 && local.x <= 8)
            || (local.x >= -9 && local.x <= -3 && abs(abs(local.y-2) - (local.x+9)) <= 1);
    } else if (layout < 0.75 && pos.x > 2300) {
        // The player selector always uses Space for X.
        mark = (abs(local.x)<=9 && local.y>=2 && local.y<=3) ||
               (abs(local.x)>=8 && abs(local.x)<=9 && local.y>=-2 && local.y<=3);
    } else {
        mark = (local.x >= -5 && local.x <= -3 && abs(local.y) <= 7)
            || (local.x >= -5 && local.x <= 5 && local.y >= -7 && local.y <= -5)
            || (local.x >= -5 && local.x <= 3 && local.y >= -1 && local.y <= 1);
    }
    return float4((mark ? 0.06 : shade).xxx, 1);
}

technique CoolFoxPcPrompts < ui_label = "GTA 6 PC prompts"; >
{
    pass Detect { VertexShader = Fullscreen; PixelShader = detect_menu; RenderTarget = MenuMatch; }
    pass Draw { VertexShader = PromptVertex; PixelShader = keycaps; VertexCount = 18; ColorWriteMask = 7; }
}
