"""
M1 radar encoder: the 3-block CNN of the deployed gesture model (network_6ch.py, 1.02 M MACs) with its
10-way classification head replaced by a projection into a D-dimensional joint radar-text space.
The L2 normalization and the cosine similarity to the label bank are NOT part of this graph: they run
in float on the M4F after the int8 network (firmware/src/m1_core.c), so the converter sees a plain
conv/BN/ReLU/pool/FC network.
"""
import torch
import torch.nn as nn
import torch.nn.functional as F

EMB_DIM = 64


class M1Encoder(nn.Module):
    def __init__(self, emb_dim=EMB_DIM, in_ch=6):
        super().__init__()
        self.conv1 = nn.Conv2d(in_ch, 16, 3, stride=(1, 2), padding=(1, 1))
        self.bn1 = nn.BatchNorm2d(16)
        self.conv2 = nn.Conv2d(16, 32, 3, stride=(2, 2), padding=0)
        self.bn2 = nn.BatchNorm2d(32)
        self.conv3 = nn.Conv2d(32, 64, 3, stride=(2, 2), padding=0)
        self.bn3 = nn.BatchNorm2d(64)
        self.pool = nn.MaxPool2d(2, 2)
        self.drop = nn.Dropout(0.15)
        self.proj = nn.Linear(256, emb_dim)

    def forward(self, x):                          # [B, 6, 20, 40] -> [B, D] (not normalized)
        x = F.relu(self.bn1(self.conv1(x)))
        x = F.relu(self.bn2(self.conv2(x)))
        x = F.relu(self.bn3(self.conv3(x)))
        x = F.relu(self.pool(x))
        x = torch.flatten(x, 1)
        return self.proj(self.drop(x))


class TextProjection(nn.Module):
    """Maps frozen sentence-encoder embeddings (E dims) into the joint space. Runs offline only."""

    def __init__(self, text_dim, emb_dim=EMB_DIM):
        super().__init__()
        self.lin = nn.Linear(text_dim, emb_dim, bias=False)

    def forward(self, e):                          # [K, T, E] -> [K, D], prompt-ensembled, normalized
        z = F.normalize(self.lin(e), dim=-1).mean(1)
        return F.normalize(z, dim=-1)


def similarity_logits(z_radar, bank, logit_scale):
    """CLIP-style logits: scale * cos(radar embedding, label embedding)"""
    return logit_scale * F.normalize(z_radar, dim=-1) @ bank.t()
